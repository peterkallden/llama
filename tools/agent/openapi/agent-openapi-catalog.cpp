#include "agent-openapi-catalog.h"
#include "../tooling/agent-result-view.h"
#include "agent/tooling/schema/tool-schema-compact.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace {

bool is_http_method(const std::string & value) {
    static const std::set<std::string> methods = {
        "get", "head", "post", "put", "patch", "delete", "options", "trace"
    };
    return methods.find(value) != methods.end();
}

agent_openapi_access default_access(const std::string & method) {
    if (method == "get" || method == "head") return agent_openapi_access::read;
    if (method == "delete") return agent_openapi_access::destructive;
    return agent_openapi_access::write;
}

std::string make_operation_id(const std::string & method, const std::string & path) {
    std::string result = method;
    for (const char c : path) {
        if (std::isalnum(static_cast<unsigned char>(c))) result += c;
        else result += '_';
    }
    return result;
}

std::string canonical_parameter_name(const std::string & value) {
    std::string result;
    result.reserve(value.size());
    for (const char character : value) {
        if (std::isalnum(static_cast<unsigned char>(character))) {
            result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(character))));
        }
    }
    return result;
}

const std::string * find_query_parameter(
        const std::vector<std::string> & parameters,
        std::initializer_list<const char *> names) {
    for (const auto & parameter : parameters) {
        const auto canonical = canonical_parameter_name(parameter);
        for (const char * name : names) {
            if (canonical == name) return &parameter;
        }
    }
    return nullptr;
}

agent_openapi_paging_contract classify_paging_contract(
        const std::vector<std::string> & query_parameters) {
    agent_openapi_paging_contract paging;
    if (const auto * parameter = find_query_parameter(
            query_parameters, {"perpage", "pagesize", "limit", "maxresults"})) {
        paging.page_size_parameter = *parameter;
    }
    if (const auto * parameter = find_query_parameter(
            query_parameters, {"page", "pagenumber"})) {
        paging.page_parameter = *parameter;
    }
    if (const auto * parameter = find_query_parameter(query_parameters, {"offset", "skip"})) {
        paging.page_parameter = *parameter;
    }
    if (const auto * parameter = find_query_parameter(
            query_parameters, {"cursor", "pagecursor", "nextcursor", "pageafter", "pagetoken", "continuationtoken"})) {
        paging.cursor_parameter = *parameter;
    }
    if (const auto * parameter = find_query_parameter(
            query_parameters, {"select", "fields", "fieldmask", "projection"})) {
        paging.projection_parameter = *parameter;
    }

    if (!paging.cursor_parameter.empty()) paging.kind = agent_openapi_paging_kind::cursor;
    else if (!paging.page_parameter.empty() &&
            (canonical_parameter_name(paging.page_parameter) == "offset" ||
             canonical_parameter_name(paging.page_parameter) == "skip")) {
        paging.kind = agent_openapi_paging_kind::offset;
    } else if (!paging.page_parameter.empty()) paging.kind = agent_openapi_paging_kind::page_number;
    else if (!paging.page_size_parameter.empty()) paging.kind = agent_openapi_paging_kind::bounded_collection;
    return paging;
}

bool configure_paging_response(const nlohmann::json & operation_spec,
        agent_openapi_operation & operation, std::string & error) {
    using json = nlohmann::json;
    auto & paging = operation.paging;
    const auto schema = json::parse(operation.result_schema_json, nullptr, false);
    const auto properties = schema.is_object() ? schema.value("properties", json::object()) : json::object();
    if (properties.is_object()) {
        for (const char * key : {"results", "items", "data", "records"}) {
            const auto found = properties.find(key);
            if (found != properties.end() && found->is_object() && found->contains("type") && (*found)["type"] == "array") {
                paging.items_pointer = std::string("/") + key;
                break;
            }
        }
        for (const char * pointer : {"/meta/next_cursor", "/next_cursor", "/pagination/next_cursor",
                "/nextCursor", "/next_page_token"}) {
            // Translate a response pointer into its schema property path.
            std::string schema_path;
            std::string token;
            for (size_t index = 1; index <= std::string(pointer).size(); ++index) {
                if (pointer[index] == '/' || pointer[index] == '\0') {
                    schema_path += "/properties/" + token;
                    token.clear();
                } else token.push_back(pointer[index]);
            }
            if (schema.contains(json::json_pointer(schema_path))) {
                paging.next_cursor_pointer = pointer;
                break;
            }
        }
    }
    const auto declaration = operation_spec.find("x-agent-pagination");
    if (declaration == operation_spec.end()) return true;
    if (!declaration->is_object()) {
        error = "OpenAPI x-agent-pagination must be an object";
        return false;
    }
    for (const auto & field : declaration->items()) {
        if (field.key() == "initial_cursor") {
            if (!field.value().is_string() || field.value().get_ref<const std::string &>().empty() ||
                    field.value().get_ref<const std::string &>().size() > 4096) {
                error = "OpenAPI pagination initial_cursor must be a nonempty string of at most 4096 bytes";
                return false;
            }
            paging.initial_cursor = field.value().get<std::string>();
            continue;
        }
        if (field.key() == "cursor_parameter") {
            if (!field.value().is_string() ||
                    std::find(operation.query_parameters.begin(), operation.query_parameters.end(),
                        field.value().get<std::string>()) == operation.query_parameters.end()) {
                error = "OpenAPI pagination cursor_parameter must name a declared query parameter";
                return false;
            }
            paging.cursor_parameter = field.value().get<std::string>();
            paging.kind = agent_openapi_paging_kind::cursor;
            continue;
        }
        if (field.key() != "items_pointer" && field.key() != "next_cursor_pointer") {
            error = "OpenAPI x-agent-pagination has an unsupported field";
            return false;
        }
        if (!field.value().is_string() || field.value().get<std::string>().empty() ||
                field.value().get_ref<const std::string &>().front() != '/') {
            error = "OpenAPI pagination response paths must be nonempty JSON pointers";
            return false;
        }
        try { const json::json_pointer pointer(field.value().get<std::string>()); (void) pointer; }
        catch (const json::exception &) {
            error = "OpenAPI pagination response path is not a valid JSON pointer";
            return false;
        }
        if (field.key() == "items_pointer") paging.items_pointer = field.value().get<std::string>();
        else paging.next_cursor_pointer = field.value().get<std::string>();
    }
    if (!paging.initial_cursor.empty() && paging.cursor_parameter.empty()) {
        error = "OpenAPI pagination initial_cursor requires a declared cursor query parameter";
        return false;
    }
    if (!paging.next_cursor_pointer.empty() &&
            (paging.next_cursor_pointer == paging.items_pointer ||
             paging.next_cursor_pointer.rfind(paging.items_pointer + "/", 0) == 0 ||
             paging.items_pointer.rfind(paging.next_cursor_pointer + "/", 0) == 0)) {
        error = "OpenAPI pagination items and cursor paths must not overlap";
        return false;
    }
    if (paging.items_pointer == "/pagination" || paging.items_pointer.rfind("/pagination/", 0) == 0) {
        error = "OpenAPI pagination items path conflicts with host coverage metadata";
        return false;
    }
    return true;
}

bool policy_allows(
        const agent_openapi_operation & operation,
        const agent_host_openapi_provider_config & config,
        const agent_host_openapi_operation_policy * override_policy) {
    if (override_policy != nullptr && !override_policy->enabled) return false;
    if (config.exposure == "exclude" && override_policy != nullptr) return false;
    if (config.exposure == "include" && override_policy == nullptr) return false;

    const std::string access = override_policy != nullptr && !override_policy->access.empty()
        ? override_policy->access
        : agent_openapi_access_name(operation.access);
    if (config.access == "read_only") return access == "read";
    if (config.access == "read_write") return access == "read" || access == "write";
    return access == "read" || access == "write" || access == "destructive";
}

std::string decode_json_pointer_token(std::string token) {
    size_t cursor = 0;
    while ((cursor = token.find('~', cursor)) != std::string::npos) {
        if (token.compare(cursor, 2, "~1") == 0) {
            token.replace(cursor, 2, "/");
        } else if (token.compare(cursor, 2, "~0") == 0) {
            token.replace(cursor, 2, "~");
        } else {
            ++cursor;
        }
    }
    return token;
}

const nlohmann::json * local_component_target(
        const nlohmann::json & document,
        const std::string & ref,
        std::string & error) {
    const std::string prefix = "#/components/";
    if (ref.rfind(prefix, 0) != 0) {
        error = "OpenAPI external or non-component refs are not supported: " + ref;
        return nullptr;
    }
    const std::string pointer = ref.substr(prefix.size());
    const size_t separator = pointer.find('/');
    const std::string section = decode_json_pointer_token(
        separator == std::string::npos ? pointer : pointer.substr(0, separator));
    static const std::set<std::string> supported_sections = {
        "headers", "parameters", "requestBodies", "responses", "schemas"
    };
    if (!supported_sections.count(section)) {
        error = "OpenAPI component ref section is not supported: " + section;
        return nullptr;
    }
    const auto components_it = document.find("components");
    if (components_it == document.end() || !components_it->is_object()) {
        error = "OpenAPI ref requires a components object: " + ref;
        return nullptr;
    }
    const auto section_it = components_it->find(section);
    if (section_it == components_it->end()) {
        error = "OpenAPI ref section is missing: " + ref;
        return nullptr;
    }
    const nlohmann::json * current = &*section_it;
    size_t cursor = separator == std::string::npos ? pointer.size() : separator + 1;
    while (cursor <= pointer.size()) {
        const size_t next = pointer.find('/', cursor);
        const std::string token = decode_json_pointer_token(
            pointer.substr(cursor, next == std::string::npos ? std::string::npos : next - cursor));
        if (token.empty() || !current->is_object()) {
            error = "OpenAPI ref target is invalid: " + ref;
            return nullptr;
        }
        const auto item_it = current->find(token);
        if (item_it == current->end()) {
            error = "OpenAPI ref target was not found: " + ref;
            return nullptr;
        }
        current = &*item_it;
        if (next == std::string::npos) break;
        cursor = next + 1;
    }
    return current;
}

bool resolve_local_refs(
        const nlohmann::json & document,
        nlohmann::json & value,
        std::set<std::string> & active_refs,
        std::string & error,
        size_t depth = 0) {
    constexpr size_t max_ref_depth = 32;
    if (depth > max_ref_depth) {
        error = "OpenAPI component ref nesting exceeds the supported depth";
        return false;
    }
    if (value.is_object() && value.contains("$ref") && value["$ref"].is_string()) {
        const std::string ref = value["$ref"].get<std::string>();
        if (active_refs.count(ref)) return true;
        const auto * target = local_component_target(document, ref, error);
        if (target == nullptr) return false;
        active_refs.insert(ref);
        nlohmann::json resolved = *target;
        if (!resolve_local_refs(document, resolved, active_refs, error, depth + 1)) {
            active_refs.erase(ref);
            return false;
        }
        if (value.is_object() && resolved.is_object()) {
            for (const auto & item : value.items()) {
                if (item.key() == "$ref") continue;
                auto sibling = item.value();
                if (!resolve_local_refs(document, sibling, active_refs, error, depth + 1)) {
                    active_refs.erase(ref);
                    return false;
                }
                resolved[item.key()] = std::move(sibling);
            }
        }
        active_refs.erase(ref);
        value = std::move(resolved);
        return true;
    }
    if (value.is_object()) {
        for (auto & item : value.items()) {
            if (!resolve_local_refs(document, item.value(), active_refs, error, depth + 1)) return false;
        }
    } else if (value.is_array()) {
        for (auto & item : value) {
            if (!resolve_local_refs(document, item, active_refs, error, depth + 1)) return false;
        }
    }
    return true;
}

bool operation_input_schema(
        const nlohmann::json & document,
        const nlohmann::json & path_item,
        const nlohmann::json & operation,
        std::vector<std::string> & path_parameters,
        std::vector<std::string> & query_parameters,
        std::map<std::string, std::string> & query_parameter_styles,
        std::map<std::string, bool> & query_parameter_explode,
        std::string & query_parameter_map,
        std::string & error,
        std::string & output) {
    nlohmann::json schema = {
        {"type", "object"},
        {"properties", nlohmann::json::object()},
        {"required", nlohmann::json::array()},
    };
    nlohmann::json inferable = nlohmann::json::array();
    std::vector<std::string> parameter_order;
    std::map<std::string, nlohmann::json> parameter_schemas;
    std::map<std::string, std::string> parameter_descriptions;
    std::map<std::string, bool> parameter_required;
    std::map<std::string, bool> parameter_inferable;
    auto collect_parameters = [&](const nlohmann::json & parameters) {
        if (!parameters.is_array()) return true;
        for (const auto & raw_parameter : parameters) {
            auto parameter = raw_parameter;
            std::set<std::string> active_refs;
            if (!resolve_local_refs(document, parameter, active_refs, error)) return false;
            if (!parameter.is_object() || !parameter.value("name", "").size()) continue;
            const std::string name = parameter.value("name", "");
            const std::string location = parameter.value("in", "");
            if (location == "path" && std::find(path_parameters.begin(), path_parameters.end(), name) == path_parameters.end()) path_parameters.push_back(name);
            if (location == "query" && std::find(query_parameters.begin(), query_parameters.end(), name) == query_parameters.end()) query_parameters.push_back(name);
            if (location == "query") {
                const std::string style = parameter.value("style", "form");
                if (style != "form" && style != "spaceDelimited" &&
                        style != "pipeDelimited" && style != "deepObject") {
                    error = "Unsupported OpenAPI query parameter style: " + style;
                    return false;
                }
                query_parameter_styles[name] = style;
                query_parameter_explode[name] = parameter.value("explode", style == "form");
            }
            if (parameter_schemas.find(name) == parameter_schemas.end()) parameter_order.push_back(name);
            auto parameter_schema = parameter.value("schema", nlohmann::json({{"type", "string"}}));
            std::set<std::string> schema_refs;
            if (!resolve_local_refs(document, parameter_schema, schema_refs, error)) return false;
            parameter_schemas[name] = std::move(parameter_schema);
            parameter_descriptions[name] = parameter.value("description", "");
            parameter_required[name] = parameter.value("required", false);
            parameter_inferable[name] = parameter.value("x-agent-inferable", false);
        }
        return true;
    };
    if (!collect_parameters(path_item.value("parameters", nlohmann::json::array())) ||
            !collect_parameters(operation.value("parameters", nlohmann::json::array()))) return false;
    if (operation.contains("x-agent-query-parameter-map")) {
        const auto & map_name = operation["x-agent-query-parameter-map"];
        if (!map_name.is_string() || map_name.get<std::string>().empty()) {
            error = "x-agent-query-parameter-map must name an argument";
            return false;
        }
        query_parameter_map = map_name.get<std::string>();
        if (std::find(query_parameters.begin(), query_parameters.end(), query_parameter_map) != query_parameters.end() ||
                parameter_schemas.find(query_parameter_map) != parameter_schemas.end()) {
            error = "OpenAPI query parameter map conflicts with a declared parameter";
            return false;
        }
        schema["properties"][query_parameter_map] = {
            {"type", "object"},
            {"additionalProperties", {
                {"oneOf", nlohmann::json::array({
                    nlohmann::json{{"type", "string"}},
                    nlohmann::json{{"type", "array"}, {"items", {{"type", "string"}}}}
                })}
            }}
        };
    }
    for (const auto & name : parameter_order) {
        schema["properties"][name] = parameter_schemas[name];
        if (!parameter_descriptions[name].empty()) {
            schema["properties"][name]["description"] = parameter_descriptions[name];
        }
        if (parameter_inferable[name]) {
            schema["properties"][name]["x-agent-inferable"] = true;
            inferable.push_back(name);
        }
        if (parameter_required[name]) schema["required"].push_back(name);
    }
    if (operation.contains("requestBody") && operation["requestBody"].is_object()) {
        auto request_body = operation["requestBody"];
        std::set<std::string> active_refs;
        if (!resolve_local_refs(document, request_body, active_refs, error)) return false;
        const auto & content = request_body.value("content", nlohmann::json::object());
        if (content.is_object() && content.contains("application/json")) {
            const auto & media = content["application/json"];
            if (media.is_object() && media.contains("schema")) {
                schema["properties"]["body"] = media["schema"];
                std::set<std::string> schema_refs;
                if (!resolve_local_refs(document, schema["properties"]["body"], schema_refs, error)) return false;
            }
            if (request_body.value("required", false)) schema["required"].push_back("body");
        }
    }
    if (!inferable.empty()) schema["x-agent-autowire-fields"] = std::move(inferable);
    if (schema["required"].empty()) schema.erase("required");
    output = schema.dump();
    return true;
}

bool operation_result_schema(
        const nlohmann::json & document,
        const nlohmann::json & operation,
        std::string & error,
        std::string & output) {
    if (!operation.contains("responses") || !operation["responses"].is_object()) {
        output = R"({"type":"object"})";
        return true;
    }
    nlohmann::json response;
    bool have_response = false;
    for (const auto code : {"200", "201", "202", "default"}) {
        const auto it = operation["responses"].find(code);
        if (it != operation["responses"].end() && it->is_object()) {
            std::set<std::string> active_refs;
            response = *it;
            if (!resolve_local_refs(document, response, active_refs, error)) return false;
            have_response = true;
            break;
        }
    }
    if (!have_response) {
        output = R"({"type":"object"})";
        return true;
    }
    const auto content = response.value("content", nlohmann::json::object());
    if (!content.is_object() || content.empty()) {
        output = R"({"type":"object"})";
        return true;
    }
    auto media = content.find("application/json");
    if (media == content.end()) media = content.begin();
    if (!media->is_object()) {
        output = R"({"type":"object"})";
        return true;
    }
    auto schema = media->value("schema", nlohmann::json({{"type", "object"}}));
    std::set<std::string> active_refs;
    if (!resolve_local_refs(document, schema, active_refs, error)) {
        return false;
    }
    output = schema.dump();
    return true;
}

bool operation_response_media_types(
        const nlohmann::json & operation,
        std::vector<std::string> & output) {
    output.clear();
    if (!operation.contains("responses") || !operation["responses"].is_object()) return true;
    nlohmann::json response;
    for (const auto code : {"200", "201", "202", "default"}) {
        const auto it = operation["responses"].find(code);
        if (it != operation["responses"].end() && it->is_object()) {
            response = *it;
            break;
        }
    }
    if (!response.is_object()) return true;
    const auto content = response.value("content", nlohmann::json::object());
    if (!content.is_object()) return true;
    // Prefer JSON when it is declared, otherwise preserve the spec's
    // representations (for example SDMX-ML XML) in its declared order.
    if (content.contains("application/json")) output.push_back("application/json");
    std::vector<std::string> remaining;
    for (auto it = content.begin(); it != content.end(); ++it) {
        if (!it.value().is_object() || it.key() == "application/json") continue;
        const auto & media_type = it.key();
        if (media_type.empty() || media_type.size() > 128 ||
                media_type.find_first_of("\r\n\t ") != std::string::npos) continue;
        remaining.push_back(media_type);
    }
    std::sort(remaining.begin(), remaining.end());
    output.insert(output.end(), remaining.begin(), remaining.end());
    return true;
}

std::string collection_path_for(const std::string & path, std::string & item_parameter) {
    item_parameter.clear();
    std::string collection_path;
    size_t cursor = 0;
    while (cursor < path.size()) {
        const size_t open = path.find('{', cursor);
        if (open == std::string::npos) {
            collection_path += path.substr(cursor);
            break;
        }
        collection_path += path.substr(cursor, open - cursor);
        const size_t close = path.find('}', open + 1);
        if (close == std::string::npos || !item_parameter.empty()) return {};
        item_parameter = path.substr(open + 1, close - open - 1);
        cursor = close + 1;
    }
    while (collection_path.size() > 1 && collection_path.back() == '/') collection_path.pop_back();
    return collection_path.empty() ? "/" : collection_path;
}

bool operation_security(
        const nlohmann::json & document,
        const nlohmann::json & operation,
        const std::set<std::string> & known_schemes,
        bool & required,
        std::vector<std::string> & schemes,
        std::string & error) {
    required = false;
    schemes.clear();
    const nlohmann::json * security = nullptr;
    if (operation.contains("security")) security = &operation["security"];
    else if (document.contains("security")) security = &document["security"];
    if (security == nullptr) return true;
    if (!security->is_array()) {
        error = "OpenAPI security must be an array";
        return false;
    }
    // An empty security requirement explicitly makes the operation public.
    if (security->empty()) return true;
    for (const auto & requirement : *security) {
        if (!requirement.is_object()) {
            error = "OpenAPI security requirements must be objects";
            return false;
        }
        for (const auto & item : requirement.items()) {
            if (!known_schemes.count(item.key())) {
                error = "OpenAPI operation references unknown security scheme: " + item.key();
                return false;
            }
            if (std::find(schemes.begin(), schemes.end(), item.key()) == schemes.end()) {
                schemes.push_back(item.key());
            }
        }
    }
    required = !schemes.empty();
    return true;
}

const nlohmann::json * result_collection(
        const nlohmann::json & value,
        std::string & source_pointer,
        bool allow_items_envelope = false) {
    source_pointer.clear();
    if (value.is_array()) return &value;
    if (!value.is_object()) return nullptr;
    for (const char * field : {"results", "data"}) {
        const auto found = value.find(field);
        if (found != value.end() && found->is_array()) {
            source_pointer = std::string("/") + field;
            return &*found;
        }
    }
    if (allow_items_envelope) {
        const auto found = value.find("items");
        if (found != value.end() && found->is_array()) {
            source_pointer = "/items";
            return &*found;
        }
    }
    return nullptr;
}

bool schema_declares_items_array(const std::string & schema_json) {
    if (schema_json.empty()) return false;
    const auto schema = nlohmann::json::parse(schema_json, nullptr, false);
    if (!schema.is_object()) return false;
    const auto properties = schema.find("properties");
    if (properties == schema.end() || !properties->is_object()) return false;
    const auto items = properties->find("items");
    return items != properties->end() && items->is_object() &&
        items->value("type", std::string{}) == "array";
}

}

bool classify_agent_openapi_result_json(
        const std::string & structured_content_json,
        const agent_openapi_result_projection_limits & limits,
        agent_openapi_result_projection & projection,
        std::string & error,
        const std::string & result_schema_json,
        const std::string & items_pointer) {
    projection = {};
    if (structured_content_json.size() > limits.max_bytes) {
        projection.reason = "structured API result exceeds the materialization byte limit";
        error.clear();
        return true;
    }
    const auto value = nlohmann::json::parse(structured_content_json, nullptr, false);
    if (value.is_discarded()) {
        error = "OpenAPI structured result is not valid JSON";
        return false;
    }
    std::string source_pointer;
    const nlohmann::json * rows = nullptr;
    if (!items_pointer.empty()) {
        try {
            const nlohmann::json::json_pointer pointer(items_pointer);
            if (value.contains(pointer) && value.at(pointer).is_array()) {
                rows = &value.at(pointer);
                source_pointer = items_pointer;
            }
        } catch (const nlohmann::json::exception &) {
            error = "invalid configured collection pointer";
            return false;
        }
    } else {
        rows = result_collection(value, source_pointer,
            schema_declares_items_array(result_schema_json));
    }
    if (rows == nullptr || rows->empty() || rows->size() > limits.max_rows) {
        projection.reason = rows != nullptr && rows->size() > limits.max_rows
            ? "collection exceeds the materialization row limit"
            : "result is not a non-empty bounded JSON collection";
        error.clear();
        return true;
    }
    std::set<std::string> columns;
    size_t cells = 0;
    for (const auto & row : *rows) {
        if (!row.is_object()) {
            projection.reason = "collection contains a non-object item";
            error.clear();
            return true;
        }
        cells += row.size();
        if (cells > limits.max_cells) {
            projection.reason = "collection exceeds the materialization cell limit";
            error.clear();
            return true;
        }
        for (const auto & item : row.items()) {
            if (!(item.value().is_null() || item.value().is_boolean() ||
                    item.value().is_number() || item.value().is_string())) {
                projection.reason = "collection contains nested or heterogeneous values";
                error.clear();
                return true;
            }
            columns.insert(item.key());
        }
        if (columns.size() > limits.max_columns) {
            projection.reason = "collection exceeds the materialization column limit";
            error.clear();
            return true;
        }
    }
    projection.kind = agent_openapi_result_projection_kind::dataset;
    projection.row_count = rows->size();
    projection.columns.assign(columns.begin(), columns.end());
    projection.rows_json = rows->dump();
    projection.source_pointer = std::move(source_pointer);
    projection.reason = "bounded shallow JSON collection is dataset-compatible";
    error.clear();
    return true;
}

std::string agent_openapi_access_name(agent_openapi_access access) {
    switch (access) {
        case agent_openapi_access::read: return "read";
        case agent_openapi_access::write: return "write";
        case agent_openapi_access::destructive: return "destructive";
    }
    return "write";
}

const char * agent_openapi_paging_kind_name(agent_openapi_paging_kind kind) {
    switch (kind) {
        case agent_openapi_paging_kind::none: return "none";
        case agent_openapi_paging_kind::bounded_collection: return "bounded_collection";
        case agent_openapi_paging_kind::page_number: return "page_number";
        case agent_openapi_paging_kind::offset: return "offset";
        case agent_openapi_paging_kind::cursor: return "cursor";
    }
    return "none";
}

bool build_agent_openapi_catalog(
        const nlohmann::json & document,
        const agent_host_openapi_provider_config & config,
        agent_openapi_catalog & catalog,
        std::string & error) {
    if (!document.is_object() || document.value("openapi", "").empty()) {
        error = "OpenAPI provider requires an OpenAPI document";
        return false;
    }
    if (!document.contains("paths") || !document["paths"].is_object()) {
        error = "OpenAPI document is missing paths";
        return false;
    }
    catalog = {};
    catalog.provider_id = config.id;
    catalog.base_url = config.base_url;
    catalog.prefix = config.prefix.empty() ? config.id : config.prefix;
    catalog.additional_families = config.additional_families;

    std::set<std::string> known_security_schemes;
    const auto components = document.value("components", nlohmann::json::object());
    const auto schemes = components.value("securitySchemes", nlohmann::json::object());
    if (schemes.is_object()) {
        for (const auto & item : schemes.items()) {
            if (!item.value().is_object()) continue;
            agent_openapi_security_scheme scheme;
            scheme.name = item.key();
            scheme.type = item.value().value("type", "");
            scheme.scheme = item.value().value("scheme", "");
            scheme.parameter_name = item.value().value("name", "");
            scheme.location = item.value().value("in", "");
            if (scheme.type == "oauth2") {
                const auto flows = item.value().value("flows", nlohmann::json::object());
                if (flows.is_object() && flows.contains("clientCredentials") &&
                        flows["clientCredentials"].is_object()) {
                    scheme.flow = "clientCredentials";
                    scheme.token_url = flows["clientCredentials"].value("tokenUrl", "");
                }
            }
            if (scheme.type.empty()) continue;
            known_security_schemes.insert(scheme.name);
            catalog.security_schemes.push_back(std::move(scheme));
        }
    }

    for (auto path_it = document["paths"].begin(); path_it != document["paths"].end(); ++path_it) {
        if (!path_it.value().is_object()) continue;
        for (auto operation_it = path_it.value().begin(); operation_it != path_it.value().end(); ++operation_it) {
            const std::string method = operation_it.key();
            if (!is_http_method(method) || !operation_it.value().is_object()) continue;
            const auto & path_item = path_it.value();
            const auto & value = operation_it.value();
            agent_openapi_operation operation;
            operation.method = method;
            operation.path = path_it.key();
            operation.operation_id = value.value("operationId", make_operation_id(method, operation.path));
            operation.summary = value.value("summary", "");
            operation.description = value.value("description", operation.summary);
            operation.access = default_access(method);
            operation.read_only = operation.access == agent_openapi_access::read;
            operation.requires_confirmation = !operation.read_only;
            if (!operation_security(document, value, known_security_schemes,
                    operation.auth_required, operation.security_schemes, error)) {
                return false;
            }
            for (const auto & security_name : operation.security_schemes) {
                const auto scheme_it = std::find_if(
                    catalog.security_schemes.begin(), catalog.security_schemes.end(),
                    [&](const agent_openapi_security_scheme & scheme) {
                        return scheme.name == security_name;
                    });
                if (scheme_it != catalog.security_schemes.end()) {
                    operation.security_definitions.push_back(*scheme_it);
                }
            }
            if (!operation_input_schema(document, path_item, value, operation.path_parameters,
                    operation.query_parameters, operation.query_parameter_styles,
                    operation.query_parameter_explode, operation.query_parameter_map,
                    error, operation.input_schema_json) ||
                    !operation_result_schema(document, value, error, operation.result_schema_json)) {
                return false;
            }
            operation_response_media_types(value, operation.response_media_types);
            operation.paging = classify_paging_contract(operation.query_parameters);
            if (!configure_paging_response(value, operation, error)) return false;

            const auto policy_it = config.operations.find(operation.operation_id);
            const auto * override_policy = policy_it == config.operations.end() ? nullptr : &policy_it->second;
            if (!policy_allows(operation, config, override_policy)) continue;
            if (override_policy != nullptr) {
                const auto prefixes = nlohmann::json::parse(override_policy->parameter_prefixes_json, nullptr, false);
                if (!prefixes.is_object()) {
                    error = "OpenAPI parameter_prefixes must be an object for " + operation.operation_id;
                    return false;
                }
                for (const auto & entry : prefixes.items()) {
                    if (std::find(operation.path_parameters.begin(), operation.path_parameters.end(), entry.key()) == operation.path_parameters.end()) {
                        error = "OpenAPI parameter_prefixes names an undeclared path parameter: " + entry.key();
                        return false;
                    }
                }
                operation.result_view_json = override_policy->result_view_json;
                if (!operation.result_view_json.empty() &&
                        !agent_result_view_validate(operation.result_view_json, error)) {
                    error = "invalid result_view for provider " + config.id + " operation " + operation.operation_id + ": " + error;
                    return false;
                }
                operation.host_required_parameters = override_policy->required_parameters;
                operation.host_required_any_parameters = override_policy->required_any_parameters;
                std::string schema_error;
                if (common_project_model_input_schema_parameter_requirements(
                        operation.input_schema_json, operation.host_required_parameters,
                        operation.host_required_any_parameters, schema_error).empty()) {
                    error = "invalid OpenAPI operation policy for " + operation.operation_id + ": " + schema_error;
                    return false;
                }
            }
            if (override_policy != nullptr && !override_policy->access.empty()) {
                if (override_policy->access == "read") {
                    operation.access = agent_openapi_access::read;
                    operation.read_only = true;
                    operation.requires_confirmation = false;
                } else if (override_policy->access == "destructive") {
                    operation.access = agent_openapi_access::destructive;
                } else if (override_policy->access == "write") {
                    operation.access = agent_openapi_access::write;
                }
            }
            catalog.operations.push_back(std::move(operation));
        }
    }
    for (const auto & policy : config.operations) {
        if (policy.second.result_view_json.empty()) continue;
        if (std::none_of(catalog.operations.begin(), catalog.operations.end(),
                [&](const auto & op) { return op.operation_id == policy.first; })) {
            error = "result_view operation is not exposed: " + config.id + "." + policy.first;
            return false;
        }
    }
    for (const auto & item : catalog.operations) {
        std::string item_parameter;
        const std::string collection_path = collection_path_for(item.path, item_parameter);
        if (item_parameter.empty() || collection_path.empty()) continue;
        for (const auto & collection : catalog.operations) {
            if (collection.operation_id == item.operation_id || collection.path != collection_path) continue;
            if (!collection.read_only || item.method != "get") continue;
            catalog.relations.push_back({
                collection.operation_id,
                item.operation_id,
                collection_path,
                item_parameter});
        }
    }
    if (catalog.operations.empty() && config.exposure == "include") {
        error = "OpenAPI include policy did not expose any operations";
        return false;
    }
    return true;
}

std::string agent_openapi_exposed_tool_name(
        const agent_openapi_catalog & catalog,
        const agent_openapi_operation & operation) {
    return catalog.prefix.empty() ? operation.operation_id : catalog.prefix + "." + operation.operation_id;
}

bool make_agent_openapi_item_references(
        const agent_openapi_catalog & catalog,
        const std::string & collection_operation_id,
        const std::string & structured_content_json,
        const agent_openapi_result_projection_limits & limits,
        std::vector<agent_openapi_item_reference> & references,
        std::string & error) {
    references.clear();
    if (structured_content_json.size() > limits.max_bytes) {
        error = "OpenAPI collection exceeds the materialization byte limit";
        return false;
    }
    const auto value = nlohmann::json::parse(structured_content_json, nullptr, false);
    const auto operation = std::find_if(catalog.operations.begin(), catalog.operations.end(),
        [&](const auto & item) { return item.operation_id == collection_operation_id; });
    if (operation == catalog.operations.end()) {
        error = "OpenAPI collection operation is unavailable";
        return false;
    }
    // Honor the resolved response contract, including explicitly declared
    // nested collections. Do not silently switch to another envelope field.
    const nlohmann::json * rows = value.is_array() ? &value : nullptr;
    if (!rows && !value.is_discarded()) {
        try {
            const nlohmann::json::json_pointer pointer(operation->paging.items_pointer);
            if (value.contains(pointer) && value.at(pointer).is_array()) rows = &value.at(pointer);
        } catch (const nlohmann::json::exception &) {
            error = "OpenAPI collection response pointer is invalid";
            return false;
        }
    }
    if (rows == nullptr) {
        error = "OpenAPI item references require a JSON collection";
        return false;
    }
    if (rows->size() > limits.max_rows) {
        error = "OpenAPI collection exceeds the materialization row limit";
        return false;
    }
    const auto relation_it = std::find_if(
        catalog.relations.begin(), catalog.relations.end(),
        [&](const agent_openapi_relation & relation) {
            return relation.collection_operation_id == collection_operation_id;
        });
    if (relation_it == catalog.relations.end()) {
        error = "OpenAPI collection operation has no item relation";
        return false;
    }
    for (size_t index = 0; index < rows->size(); ++index) {
        const auto & row = (*rows)[index];
        if (!row.is_object()) continue;
        const auto item_it = row.find(relation_it->item_parameter);
        if (item_it == row.end() || item_it->is_null() ||
                !(item_it->is_string() || item_it->is_boolean() || item_it->is_number())) continue;
        std::string item_value;
        if (item_it->is_string()) item_value = item_it->get<std::string>();
        else if (item_it->is_boolean()) item_value = item_it->get<bool>() ? "true" : "false";
        else item_value = item_it->dump();
        if (item_value.empty()) continue;
        references.push_back({
            relation_it->item_operation_id + "#" + std::to_string(index + 1),
            catalog.provider_id,
            relation_it->collection_operation_id,
            relation_it->item_operation_id,
            relation_it->item_parameter,
            std::move(item_value),
            index});
    }
    error.clear();
    return true;
}
