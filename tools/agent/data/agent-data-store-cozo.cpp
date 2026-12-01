#include "agent-data-store-cozo.h"
#include "agent-data-store-cozo-aggregate.h"
#include "agent-data-store-cozo-encoding.h"
#include "agent-data-store-cozo-join.h"
#include "agent-data-store-cozo-reader.h"
#include "agent-data-store-cozo-query.h"
#include "agent-data-store-cozo-schema.h"
#include "hash/hash.h"
#include "agent/investigation-access.h"

extern "C" {
#include <cozo_c.h>
}
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

using json = nlohmann::ordered_json;

namespace {

std::string normalized_dataset_name(const std::string & value) {
    std::string result;
    for (const unsigned char ch : value) {
        if (!std::isspace(ch)) result += static_cast<char>(std::tolower(ch));
    }
    return result;
}

common_agent_dataset_column_type infer_dataset_column_type(const json & value) {
    if (value.is_null()) return common_agent_dataset_column_type::null_;
    if (value.is_boolean()) return common_agent_dataset_column_type::boolean;
    if (value.is_number_integer()) return common_agent_dataset_column_type::integer;
    if (value.is_number_float()) return common_agent_dataset_column_type::decimal;
    if (value.is_string()) return common_agent_dataset_column_type::string;
    return common_agent_dataset_column_type::unknown;
}

bool materialize_data_result(
        common_agent_cozo_data_store & store,
        const std::string & operation,
        const json & request,
        std::string & result_json,
        std::string & error) {
    if (!request.value("materialize", false)) return true;
    if (!request.contains("result_dataset") || !request["result_dataset"].is_string() ||
            request["result_dataset"].get<std::string>().empty()) {
        error = "materialized data operation requires result_dataset";
        return false;
    }
    const auto result = json::parse(result_json, nullptr, false);
    if (!result.is_object() || result.value("scan_truncated", false) || result.value("result_truncated", false)) {
        error = "cannot materialize a truncated data operation result";
        return false;
    }
    if (!result.contains("rows") || !result["rows"].is_array()) {
        error = "data operation did not produce materializable rows";
        return false;
    }
    std::vector<std::string> parents;
    if (operation == "data.join") {
        parents = {request.value("left", std::string()), request.value("right", std::string())};
    } else {
        parents = {request.value("dataset", std::string())};
    }
    common_agent_dataset_descriptor first_parent;
    if (parents.empty() || parents.front().empty() || !store.get_dataset_descriptor(parents.front(), first_parent, error)) {
        if (error.empty()) error = "materialized data operation requires parent dataset metadata";
        return false;
    }
    common_agent_dataset_descriptor descriptor;
    descriptor.ref.uri = request["result_dataset"].get<std::string>();
    descriptor.ref.name = descriptor.ref.uri.substr(descriptor.ref.uri.find_last_of('/') + 1);
    descriptor.ref.row_count = result["rows"].size();
    descriptor.ref.source_resource_uri = first_parent.ref.source_resource_uri;
    descriptor.ref.content_hash = first_parent.ref.content_hash;
    descriptor.ref.source_provider = first_parent.ref.source_provider;
    descriptor.ref.source_operation = first_parent.ref.source_operation;
    descriptor.ref.source_request_json = first_parent.ref.source_request_json;
    descriptor.ref.retrieved_at = first_parent.ref.retrieved_at;
    descriptor.ref.source_representation = "derived-dataset";
    descriptor.lineage.parent_dataset_uris = parents;
    descriptor.lineage.operation = operation;
    descriptor.lineage.operation_summary = "Materialized bounded result of " + operation;
    descriptor.origin.kind = "derived";
    descriptor.origin.source_representation_uri = first_parent.origin.source_representation_uri;
    descriptor.origin.source_node_id = first_parent.origin.source_node_id;
    descriptor.origin.table_index = first_parent.origin.table_index;
    descriptor.origin.section_path = first_parent.origin.section_path;
    descriptor.origin.caption = first_parent.origin.caption;
    descriptor.origin.notes = first_parent.origin.notes;
    descriptor.import_processor_id = "cozo-data-operation-v1";
    descriptor.import_processor_version = "1";
    std::vector<std::string> column_names;
    if (result.contains("columns") && result["columns"].is_array()) {
        for (const auto & column : result["columns"]) if (column.is_string()) column_names.push_back(column.get<std::string>());
    }
    std::set<std::string> column_set(column_names.begin(), column_names.end());
    for (const auto & row : result["rows"]) if (row.is_object()) for (auto it = row.begin(); it != row.end(); ++it) column_set.insert(it.key());
    if (column_set.empty()) for (const auto & column : first_parent.columns) column_set.insert(column.name);
    column_names.assign(column_set.begin(), column_set.end());
    for (const auto & name : column_names) {
        common_agent_dataset_column column;
        column.name = name;
        column.type = common_agent_dataset_column_type::unknown;
        for (size_t row_index = 0; row_index < result["rows"].size(); ++row_index) {
            const auto & row = result["rows"][row_index];
            json cell;
            if (row.is_object() && row.contains(name)) cell = row[name];
            else if (row.is_array() && result.contains("columns") && result["columns"].is_array()) {
                const auto column_index = std::find(column_names.begin(), column_names.end(), name);
                if (column_index != column_names.end()) {
                    const auto index = static_cast<size_t>(std::distance(column_names.begin(), column_index));
                    if (index < row.size()) cell = row[index];
                }
            }
            const auto type = infer_dataset_column_type(cell);
            if (type != common_agent_dataset_column_type::null_) { column.type = type; break; }
        }
        descriptor.columns.push_back(std::move(column));
    }
    descriptor.ref.column_count = descriptor.columns.size();
    if (!validate_common_agent_dataset_descriptor(descriptor, common_agent_dataset_limits{}, error)) return false;
    for (size_t index = 0; index < result["rows"].size(); ++index) {
        json row = result["rows"][index];
        if (row.is_array()) {
            json object = json::object();
            for (size_t column_index = 0; column_index < row.size() && column_index < column_names.size(); ++column_index) object[column_names[column_index]] = row[column_index];
            row = std::move(object);
        }
        if (!row.is_object() || !store.put_row(descriptor.ref.uri, std::to_string(index), row.dump(), error)) return false;
    }
    if (!store.put_dataset_descriptor(descriptor, error)) return false;
    result_json = json({
        {"dataset", descriptor.ref.uri}, {"name", descriptor.ref.name},
        {"rows", descriptor.ref.row_count}, {"columns", descriptor.ref.column_count},
        {"source", descriptor.ref.source_resource_uri},
        {"lineage", {{"parents", descriptor.lineage.parent_dataset_uris},
                      {"operation", descriptor.lineage.operation}}},
        {"materialized", true}}).dump();
    return true;
}
}

common_agent_cozo_data_store::~common_agent_cozo_data_store() { close(); }

bool common_agent_cozo_data_store::run(const std::string & script, const std::string & params_json, std::string & result_json, std::string & error) const {
    if (db_id_ < 0) { error = "Cozo data store is not open"; return false; }
    char * result = cozo_run_query(db_id_, script.c_str(), params_json.empty() ? "{}" : params_json.c_str(), false);
    if (!result) { error = "Cozo query failed without diagnostic output"; return false; }
    result_json = result; cozo_free_str(result);
    const auto parsed = json::parse(result_json, nullptr, false);
    if (parsed.is_object() && parsed.value("ok", true) == false) { error = parsed.value("message", std::string("Cozo query failed")); return false; }
    return true;
}

namespace {
std::string investigation_case_key(const std::string & case_id, const common_agent_scope & scope) {
    const auto owner = scope.project_id.empty()
        ? json{{"session_id", scope.session_id}}
        : json{{"project_id", scope.project_id}};
    return json{{"namespace_id", scope.namespace_id}, {"owner", owner}, {"case_id", case_id}}.dump();
}
std::string investigation_scope_key(const common_agent_scope & scope) {
    const auto owner = scope.project_id.empty()
        ? json{{"session_id", scope.session_id}}
        : json{{"project_id", scope.project_id}};
    return json{{"namespace_id", scope.namespace_id}, {"owner", owner}}.dump();
}
std::string research_scope_key(const common_agent_scope & scope) {
    const auto owner = scope.project_id.empty()
        ? json{{"session_id", scope.session_id}}
        : json{{"project_id", scope.project_id}};
    return json{{"namespace_id", scope.namespace_id}, {"owner", owner}}.dump();
}
bool scope_equal(const common_agent_scope & a, const common_agent_scope & b) {
    return a.namespace_id == b.namespace_id && a.project_id == b.project_id &&
        (a.project_id.empty() ? a.session_id == b.session_id : true);
}
}

bool common_agent_cozo_data_store::get_investigation_case(
        const std::string & case_id, const common_agent_scope & scope,
        common_investigation_case_revision & out, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    return load_investigation_case(case_id, scope, 0, out, error);
}

bool common_agent_cozo_data_store::load_investigation_case(
        const std::string & case_id, const common_agent_scope & scope, uint64_t revision,
        common_investigation_case_revision & out, std::string & error) {
    out = {};
    std::string raw;
    const std::string query = revision == 0
        ? "?[payload] := *agent_investigation_current[$case_key, revision, payload, revision_uri]"
        : "?[payload] := *agent_investigation_revisions[$case_key, $case_revision, payload, revision_uri]";
    if (!run(query, json{{"case_key", investigation_case_key(case_id, scope)},
            {"case_revision", revision}}.dump(), raw, error)) return false;
    const auto parsed = json::parse(raw, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("rows") || !parsed["rows"].is_array()) {
        error = "Cozo investigation case query returned invalid data"; return false;
    }
    if (parsed["rows"].empty()) { error = "investigation case was not found in this scope"; return false; }
    if (!parsed["rows"][0].is_array() || parsed["rows"][0].empty() || !parsed["rows"][0][0].is_string()) {
        error = "Cozo investigation case payload is malformed"; return false;
    }
    const auto payload = json::parse(parsed["rows"][0][0].get<std::string>(), nullptr, false);
    if (!common_investigation_case_from_json(payload, out, error)) return false;
    if (out.case_id != case_id || !scope_equal(out.scope, scope) || (revision && out.revision != revision)) {
        out = {}; error = "investigation case scope does not match its storage key"; return false;
    }
    std::string authorization_error;
    if (!common_investigation_authorize_search_sources(out, scope, *this, authorization_error)) {
        out = {}; error = "investigation case is unavailable under current source permissions"; return false;
    }
    return true;
}

bool common_agent_cozo_data_store::list_investigation_cases(
        const common_agent_scope & scope, size_t limit, const std::string & after_case_id,
        std::vector<common_investigation_case_summary> & out,
        std::string & next_cursor, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    const std::string after = after_case_id;
    out.clear(); next_cursor.clear();
    if (limit == 0 || limit > 100) { error = "investigation case list limit must be from 1 to 100"; return false; }
    std::string raw;
    if (!run("?[case_id, revision, title, question, source_id, window_start_ms, window_end_ms] := *agent_investigation_scope_index[$scope_key, case_id, revision, title, question, source_id, window_start_ms, window_end_ms, revision_uri]",
            json{{"scope_key", investigation_scope_key(scope)}}.dump(), raw, error)) return false;
    const auto parsed = json::parse(raw, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("rows") || !parsed["rows"].is_array()) {
        error = "Cozo investigation case index query returned invalid data"; return false;
    }
    std::vector<common_investigation_case_summary> cases;
    for (const auto & row : parsed["rows"]) {
        if (!row.is_array() || row.size() < 7 || !row[0].is_string() || !row[1].is_number_integer() ||
                !row[2].is_string() || !row[3].is_string() || !row[4].is_string() ||
                !row[5].is_number_integer() || !row[6].is_number_integer()) {
            error = "Cozo investigation case index contains a malformed row"; return false;
        }
        common_investigation_case_summary item;
        item.case_id = row[0].get<std::string>(); item.revision = row[1].get<uint64_t>();
        item.title = row[2].get<std::string>(); item.question = row[3].get<std::string>();
        item.source_id = row[4].get<std::string>(); item.window_start_ms = row[5].get<int64_t>();
        item.window_end_ms = row[6].get<int64_t>();
        std::string authorization_error;
        common_investigation_case_revision authorized_case;
        if (item.case_id > after && load_investigation_case(item.case_id, scope, 0, authorized_case, authorization_error))
            cases.push_back(std::move(item));
    }
    std::sort(cases.begin(), cases.end(), [](const auto & a, const auto & b) { return a.case_id < b.case_id; });
    if (cases.size() > limit) { cases.resize(limit); next_cursor = cases.back().case_id; }
    out = std::move(cases);
    error.clear(); return true;
}

bool common_agent_cozo_data_store::publish_investigation_case(
        const common_investigation_case_revision & input, uint64_t expected_revision,
        const std::string & revision_uri, common_investigation_case_revision & published,
        std::string & error) {
    return publish_investigation_case_checked(input, expected_revision, revision_uri, published, error) ==
        common_agent_publication_status::published;
}

common_agent_publication_status common_agent_cozo_data_store::publish_investigation_case_checked(
        const common_investigation_case_revision & input, uint64_t expected_revision,
        const std::string & revision_uri, common_investigation_case_revision & published,
        std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    published = {};
    if (revision_uri.empty() || revision_uri.size() > 1024) { error = "investigation revision resource URI is invalid"; return common_agent_publication_status::invalid; }
    std::string raw;
    const auto key = investigation_case_key(input.case_id, input.scope);
    if (!run("?[revision, payload, revision_uri] := *agent_investigation_current[$case_key, revision, payload, revision_uri]",
            json{{"case_key", key}}.dump(), raw, error)) return common_agent_publication_status::storage_error;
    const auto current = json::parse(raw, nullptr, false);
    if (!current.is_object() || !current.contains("rows") || !current["rows"].is_array()) {
        error = "Cozo investigation revision lookup returned invalid data"; return common_agent_publication_status::storage_error;
    }
    const uint64_t actual_revision = current["rows"].empty() ? 0 :
        (current["rows"][0].is_array() && !current["rows"][0].empty() && current["rows"][0][0].is_number_integer()
            ? current["rows"][0][0].get<uint64_t>() : UINT64_MAX);
    if (actual_revision != expected_revision) { error = "investigation case revision conflict"; return common_agent_publication_status::conflict; }
    if (expected_revision == 0 && input.revision != 1) { error = "new investigation case must start at revision one"; return common_agent_publication_status::invalid; }
    if (expected_revision > 0 && (input.case_id.empty() || input.revision != expected_revision + 1)) {
        error = "investigation update must increment the current revision exactly once"; return common_agent_publication_status::invalid;
    }
    common_investigation_case_revision next = input;
    if (expected_revision > 0) {
        if (!current["rows"][0].is_array() || current["rows"][0].size() < 3 || !current["rows"][0][2].is_string()) {
            error = "current investigation revision metadata is malformed"; return common_agent_publication_status::storage_error;
        }
        next.previous_revision_uri = current["rows"][0][2].get<std::string>();
    }
    next.fingerprint.clear();
    auto content = common_investigation_case_to_json(next);
    const std::string canonical = content.dump();
    next.fingerprint = "sha256:" + hash_sha256_hex(canonical.data(), canonical.size());
    if (!common_investigation_case_validate(next, error)) return common_agent_publication_status::invalid;
    if (!common_investigation_authorize_search_sources(next, next.scope, *this, error))
        return common_agent_publication_status::denied;
    const std::string payload = common_investigation_case_to_json(next).dump();
    const std::string current_payload = expected_revision == 0 ? std::string() :
        current["rows"][0][1].get<std::string>();
    const std::string current_uri = expected_revision == 0 ? std::string() :
        current["rows"][0][2].get<std::string>();
    const json params{{"case_key", key}, {"revision", next.revision},
        {"expected_revision", expected_revision}, {"payload", payload}, {"revision_uri", revision_uri},
        {"current_payload", current_payload}, {"current_uri", current_uri}};
    const std::string guard = expected_revision == 0
        ? "{ ?[case_key, revision, payload, revision_uri] <- [[$case_key, -1, '', '']] :ensure_not agent_investigation_current { case_key, revision, payload, revision_uri } }\n"
        : "{ ?[case_key, revision, payload, revision_uri] <- [[$case_key, $expected_revision, $current_payload, $current_uri]] :ensure agent_investigation_current { case_key, revision, payload, revision_uri } }\n";
    const std::string script = guard +
        "{ ?[case_key, revision, payload, revision_uri] <- [[$case_key, $revision, $payload, $revision_uri]] :put agent_investigation_revisions { case_key, revision => payload, revision_uri } }\n"
        "{ ?[case_key, revision, payload, revision_uri] <- [[$case_key, $revision, $payload, $revision_uri]] :put agent_investigation_current { case_key => revision, payload, revision_uri } }\n"
        "{ ?[scope_key, case_id, revision, title, question, source_id, window_start_ms, window_end_ms, revision_uri] <- [[$scope_key, $case_id, $revision, $title, $question, $source_id, $window_start_ms, $window_end_ms, $revision_uri]] :put agent_investigation_scope_index { scope_key, case_id => revision, title, question, source_id, window_start_ms, window_end_ms, revision_uri } }";
    auto indexed_params = params;
    indexed_params["scope_key"] = investigation_scope_key(next.scope);
    indexed_params["case_id"] = next.case_id;
    indexed_params["title"] = next.title;
    indexed_params["question"] = next.question;
    indexed_params["source_id"] = next.source_id;
    indexed_params["window_start_ms"] = next.window_start_ms;
    indexed_params["window_end_ms"] = next.window_end_ms;
    if (!run(script, indexed_params.dump(), raw, error)) {
        if (error.find("ensure") != std::string::npos || error.find("concurrent") != std::string::npos) {
            error = "investigation case revision conflict";
            return common_agent_publication_status::conflict;
        }
        return common_agent_publication_status::storage_error;
    }
    published = std::move(next);
    error.clear();
    return common_agent_publication_status::published;
}

bool common_agent_cozo_data_store::publish_investigation_report(
        const common_agent_scope & scope,
        const common_investigation_report_index_entry & input,
        common_investigation_report_index_entry & published,
        std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    published = {};
    if (input.case_id.empty() || input.case_id.size() > 512 || input.case_revision == 0 ||
            input.case_fingerprint.empty() || input.content_fingerprint.empty() ||
            input.report_uri.empty() || input.markdown_uri.empty() || input.source_manifest_uri.empty() ||
            input.report_uri.size() > 1024 || input.markdown_uri.size() > 1024 || input.source_manifest_uri.size() > 1024 ||
            input.visualization_uris.size() > 8) {
        error = "investigation report index entry is incomplete or exceeds its limits";
        return false;
    }
    const auto case_key = investigation_case_key(input.case_id, scope);
    common_investigation_case_revision case_revision;
    if (!load_investigation_case(input.case_id, scope, input.case_revision, case_revision, error)) return false;
    if (!scope_equal(case_revision.scope, scope) || case_revision.case_id != input.case_id ||
            case_revision.fingerprint != input.case_fingerprint || case_revision.source_id != input.source_id) {
        error = "investigation report provenance does not match its published case revision";
        return false;
    }
    const auto lookup_params = json{{"case_key", case_key}, {"case_revision", input.case_revision},
        {"content_fingerprint", input.content_fingerprint}};
    std::string raw;
    if (!run("?[payload] := *agent_investigation_report_index[$case_key, $case_revision, $content_fingerprint, payload]",
            lookup_params.dump(), raw, error)) return false;
    const auto current = json::parse(raw, nullptr, false);
    if (!current.is_object() || !current.contains("rows") || !current["rows"].is_array()) {
        error = "Cozo investigation report index lookup returned invalid data";
        return false;
    }
    auto decode = [&](const json & payload, common_investigation_report_index_entry & out) -> bool {
        if (!payload.is_object() || payload.value("case_id", std::string()) != input.case_id ||
                payload.value("case_revision", uint64_t(0)) != input.case_revision ||
                payload.value("source_id", std::string()) != input.source_id ||
                payload.value("case_fingerprint", std::string()).empty() ||
                payload.value("content_fingerprint", std::string()) != input.content_fingerprint ||
                !payload.contains("report_uri") || !payload["report_uri"].is_string() ||
                !payload.contains("markdown_uri") || !payload["markdown_uri"].is_string() ||
                !payload.contains("source_manifest_uri") || !payload["source_manifest_uri"].is_string()) return false;
        out.case_id = input.case_id;
        out.case_revision = input.case_revision;
        out.source_id = input.source_id;
        out.case_fingerprint = payload.value("case_fingerprint", std::string());
        out.content_fingerprint = payload.value("content_fingerprint", std::string());
        out.report_uri = payload["report_uri"].get<std::string>();
        out.markdown_uri = payload["markdown_uri"].get<std::string>();
        out.source_manifest_uri = payload["source_manifest_uri"].get<std::string>();
        out.visualization_uris = payload.value("visualization_uris", std::vector<std::string>{});
        out.limitations = payload.value("limitations", std::vector<std::string>{});
        out.complete = payload.value("complete", false);
        out.created_at_ms = payload.value("created_at_ms", int64_t(0));
        return true;
    };
    if (!current["rows"].empty()) {
        const auto & row = current["rows"][0];
        if (!row.is_array() || row.empty() || !row[0].is_string()) {
            error = "Cozo investigation report index contains a malformed row";
            return false;
        }
        const auto existing = json::parse(row[0].get<std::string>(), nullptr, false);
        if (!decode(existing, published)) {
            error = "Cozo investigation report index contains a conflicting entry";
            return false;
        }
        error.clear();
        return true;
    }
    const json payload{{"case_id", input.case_id}, {"case_revision", input.case_revision},
        {"source_id", input.source_id}, {"case_fingerprint", input.case_fingerprint},
        {"content_fingerprint", input.content_fingerprint}, {"report_uri", input.report_uri},
        {"markdown_uri", input.markdown_uri}, {"source_manifest_uri", input.source_manifest_uri},
        {"visualization_uris", input.visualization_uris}, {"limitations", input.limitations},
        {"complete", input.complete}, {"created_at_ms", input.created_at_ms}};
    const json params{{"case_key", case_key}, {"case_revision", input.case_revision},
        {"content_fingerprint", input.content_fingerprint}, {"payload", payload.dump()}};
    if (!run("?[case_key, case_revision, content_fingerprint, payload] <- [[$case_key, $case_revision, $content_fingerprint, $payload]] :put agent_investigation_report_index { case_key, case_revision, content_fingerprint => payload }",
            params.dump(), raw, error)) return false;
    published = input;
    error.clear();
    return true;
}

bool common_agent_cozo_data_store::list_investigation_reports(
        const common_agent_scope & scope, const std::string & case_id, uint64_t case_revision,
        std::vector<common_investigation_report_index_entry> & out, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    out.clear();
    if (case_id.empty() || case_id.size() > 512 || case_revision == 0) {
        error = "investigation report lookup requires a valid case and revision";
        return false;
    }
    std::string raw;
    if (!run("?[content_fingerprint, payload] := *agent_investigation_report_index[$case_key, $case_revision, content_fingerprint, payload]",
            json{{"case_key", investigation_case_key(case_id, scope)}, {"case_revision", case_revision}}.dump(), raw, error)) return false;
    const auto parsed = json::parse(raw, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("rows") || !parsed["rows"].is_array()) {
        error = "Cozo investigation report index query returned invalid data";
        return false;
    }
    if (parsed["rows"].empty()) { error.clear(); return true; }
    common_investigation_case_revision authorized_case;
    if (!load_investigation_case(case_id, scope, case_revision, authorized_case, error)) return false;
    for (const auto & row : parsed["rows"]) {
        if (!row.is_array() || row.size() < 2 || !row[0].is_string() || !row[1].is_string()) {
            error = "Cozo investigation report index contains a malformed row";
            out.clear();
            return false;
        }
        const auto payload = json::parse(row[1].get<std::string>(), nullptr, false);
        if (!payload.is_object() || payload.value("case_id", std::string()) != case_id ||
                payload.value("case_revision", uint64_t(0)) != case_revision ||
                payload.value("content_fingerprint", std::string()) != row[0].get<std::string>()) {
            error = "Cozo investigation report index payload does not match its key";
            out.clear();
            return false;
        }
        common_investigation_report_index_entry entry;
        entry.case_id = case_id;
        entry.case_revision = case_revision;
        entry.source_id = payload.value("source_id", std::string());
        entry.case_fingerprint = payload.value("case_fingerprint", std::string());
        entry.content_fingerprint = payload.value("content_fingerprint", std::string());
        entry.report_uri = payload.value("report_uri", std::string());
        entry.markdown_uri = payload.value("markdown_uri", std::string());
        entry.source_manifest_uri = payload.value("source_manifest_uri", std::string());
        entry.visualization_uris = payload.value("visualization_uris", std::vector<std::string>{});
        entry.limitations = payload.value("limitations", std::vector<std::string>{});
        entry.complete = payload.value("complete", false);
        entry.created_at_ms = payload.value("created_at_ms", int64_t(0));
        std::string authorization_error;
        if (entry.source_id.empty() || authorize_investigation_source(entry.source_id, scope, authorization_error))
            out.push_back(std::move(entry));
    }
    std::sort(out.begin(), out.end(), [](const auto & a, const auto & b) {
        if (a.created_at_ms != b.created_at_ms) return a.created_at_ms > b.created_at_ms;
        return a.content_fingerprint < b.content_fingerprint;
    });
    error.clear();
    return true;
}

bool common_agent_cozo_data_store::get_research_revision(
        const std::string & research_id, uint64_t revision, const common_agent_scope & scope,
        common_agent_research_revision_ref & out, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    out = {};
    if (research_id.empty() || research_id.size() > 512 || scope.namespace_id.empty() ||
            scope.session_id.empty()) { error = "research revision lookup identity is invalid"; return false; }
    const std::string key = research_scope_key(scope);
    std::string raw;
    const bool latest = revision == 0;
    const std::string query = latest
        ? "?[revision, payload_uri, fingerprint, publication_id] := *agent_research_current[$scope_key, $research_id, revision, payload_uri, fingerprint, publication_id]"
        : "?[revision, payload_uri, fingerprint, publication_id] := *agent_research_revisions[$scope_key, $research_id, $revision, payload_uri, fingerprint, publication_id]";
    if (!run(query, json{{"scope_key", key}, {"research_id", research_id}, {"revision", revision}}.dump(), raw, error)) return false;
    const auto parsed = json::parse(raw, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("rows") || !parsed["rows"].is_array()) {
        error = "Cozo research revision lookup returned invalid data"; return false;
    }
    if (parsed["rows"].empty()) { error = "research workspace was not found in this scope"; return false; }
    const auto & row = parsed["rows"][0];
    if (!row.is_array() || row.size() < 4 || !row[0].is_number_integer() ||
            !row[1].is_string() || !row[2].is_string() || !row[3].is_string()) {
        error = "Cozo research revision record is malformed"; return false;
    }
    out.research_id = research_id;
    out.revision = row[0].get<uint64_t>();
    out.parent_revision = out.revision > 0 ? out.revision - 1 : 0;
    out.payload_uri = row[1].get<std::string>();
    out.payload_fingerprint = row[2].get<std::string>();
    out.publication_id = row[3].get<std::string>();
    error.clear(); return true;
}

bool common_agent_cozo_data_store::publish_research_revision(
        const common_agent_scope & scope, const common_agent_research_revision_ref & input,
        uint64_t expected_revision, common_agent_research_revision_ref & published,
        bool & already_published, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    published = {}; already_published = false;
    if (scope.namespace_id.empty() || scope.session_id.empty() || input.research_id.empty() ||
            input.research_id.size() > 512 || input.payload_uri.empty() || input.payload_uri.size() > 1024 ||
            input.payload_fingerprint.empty() || input.payload_fingerprint.size() > 128 ||
            input.publication_id.empty() || input.publication_id.size() > 256 ||
            input.revision != expected_revision + 1 || input.parent_revision != expected_revision) {
        error = "research revision publication is incomplete or has an invalid sequence"; return false;
    }
    const std::string key = research_scope_key(scope);
    std::string raw;
    if (!run("?[revision, payload_uri, fingerprint, publication_id] := *agent_research_current[$scope_key, $research_id, revision, payload_uri, fingerprint, publication_id]",
            json{{"scope_key", key}, {"research_id", input.research_id}}.dump(), raw, error)) return false;
    auto current = json::parse(raw, nullptr, false);
    if (!current.is_object() || !current.contains("rows") || !current["rows"].is_array()) {
        error = "Cozo research revision lookup returned invalid data"; return false;
    }
    uint64_t actual = 0;
    std::string old_uri, old_fingerprint, old_publication;
    if (!current["rows"].empty()) {
        const auto & row = current["rows"][0];
        if (!row.is_array() || row.size() < 4 || !row[0].is_number_integer() ||
                !row[1].is_string() || !row[2].is_string() || !row[3].is_string()) {
            error = "Cozo research revision head is malformed"; return false;
        }
        actual = row[0].get<uint64_t>(); old_uri = row[1].get<std::string>();
        old_fingerprint = row[2].get<std::string>(); old_publication = row[3].get<std::string>();
        if (old_publication == input.publication_id && actual == input.revision &&
                old_fingerprint == input.payload_fingerprint) {
            published = input;
            published.payload_uri = old_uri;
            already_published = true;
            error.clear(); return true;
        }
    }
    if (actual != expected_revision) { error = "research workspace revision conflict"; return false; }
    const json params{{"scope_key", key}, {"research_id", input.research_id},
        {"revision", input.revision}, {"expected_revision", expected_revision},
        {"payload_uri", input.payload_uri}, {"fingerprint", input.payload_fingerprint},
        {"publication_id", input.publication_id}, {"old_uri", old_uri},
        {"old_fingerprint", old_fingerprint}, {"old_publication", old_publication}};
    const std::string guard = expected_revision == 0
        ? "{ ?[scope_key, research_id, revision, payload_uri, fingerprint, publication_id] <- [[$scope_key, $research_id, -1, '', '', '']] :ensure_not agent_research_current { scope_key, research_id, revision, payload_uri, fingerprint, publication_id } }\n"
        : "{ ?[scope_key, research_id, revision, payload_uri, fingerprint, publication_id] <- [[$scope_key, $research_id, $expected_revision, $old_uri, $old_fingerprint, $old_publication]] :ensure agent_research_current { scope_key, research_id, revision, payload_uri, fingerprint, publication_id } }\n";
    const std::string script = guard +
        "{ ?[scope_key, research_id, revision, payload_uri, fingerprint, publication_id] <- [[$scope_key, $research_id, $revision, $payload_uri, $fingerprint, $publication_id]] :put agent_research_revisions { scope_key, research_id, revision => payload_uri, fingerprint, publication_id } }\n"
        "{ ?[scope_key, research_id, revision, payload_uri, fingerprint, publication_id] <- [[$scope_key, $research_id, $revision, $payload_uri, $fingerprint, $publication_id]] :put agent_research_current { scope_key, research_id => revision, payload_uri, fingerprint, publication_id } }";
    if (!run(script, params.dump(), raw, error)) {
        if (error.find("ensure") != std::string::npos || error.find("concurrent") != std::string::npos)
            error = "research workspace revision conflict";
        return false;
    }
    published = input; error.clear(); return true;
}

bool common_agent_cozo_data_store::get_research_draft(
        const std::string & draft_id, const common_agent_scope & scope,
        common_agent_research_draft_ref & out, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    out = {};
    if (draft_id.empty() || draft_id.size() > 512 || scope.namespace_id.empty() || scope.session_id.empty()) {
        error = "research draft lookup identity is invalid"; return false;
    }
    std::string raw;
    if (!run("?[research_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms] := *agent_research_drafts[$scope_key, research_id, $draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms]",
            json{{"scope_key", research_scope_key(scope)}, {"draft_id", draft_id}}.dump(), raw, error)) return false;
    const auto parsed=json::parse(raw,nullptr,false);
    if(!parsed.is_object()||!parsed.contains("rows")||!parsed["rows"].is_array()){error="Cozo research draft lookup returned invalid data";return false;}
    if(parsed["rows"].empty()){error="research draft was not found in this scope";return false;}
    const auto & row=parsed["rows"][0];
    if(!row.is_array()||row.size()<7||!row[0].is_string()||!row[1].is_string()||!row[2].is_number_integer()||!row[3].is_number_integer()||!row[4].is_string()||!row[5].is_string()||!row[6].is_number_integer()) {error="Cozo research draft record is malformed";return false;}
    if(row[1].get<std::string>()!=scope.session_id){error="research draft belongs to a different chat session";return false;}
    out.research_id=row[0].get<std::string>();out.draft_id=draft_id;out.owner_session_id=row[1].get<std::string>();
    out.base_revision=row[2].get<uint64_t>();out.draft_revision=row[3].get<uint64_t>();out.payload_uri=row[4].get<std::string>();
    out.payload_fingerprint=row[5].get<std::string>();out.updated_at_ms=row[6].get<int64_t>();error.clear();return true;
}

bool common_agent_cozo_data_store::save_research_draft(
        const common_agent_scope & scope, const common_agent_research_draft_ref & input,
        uint64_t expected_draft_revision, common_agent_research_draft_ref & saved,
        bool & already_saved, std::string & error) {
    std::lock_guard<std::mutex> lock(investigation_mutex_);
    saved={};already_saved=false;
    if(scope.namespace_id.empty()||scope.session_id.empty()||input.research_id.empty()||input.draft_id.empty()||
            input.owner_session_id!=scope.session_id||input.payload_uri.empty()||input.payload_fingerprint.empty()||
            input.draft_revision!=expected_draft_revision+1||input.research_id.size()>512||input.draft_id.size()>512||input.payload_uri.size()>1024) {
        error="research draft publication is incomplete or not owned by this chat";return false;
    }
    const auto key=research_scope_key(scope);std::string raw;
    if(!run("?[owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms] := *agent_research_drafts[$scope_key, $research_id, $draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms]",
            json{{"scope_key",key},{"research_id",input.research_id},{"draft_id",input.draft_id}}.dump(),raw,error))return false;
    const auto current=json::parse(raw,nullptr,false);if(!current.is_object()||!current.contains("rows")||!current["rows"].is_array()){error="Cozo research draft lookup returned invalid data";return false;}
    uint64_t actual=0;std::string old_owner,old_uri,old_fingerprint;uint64_t old_base=0;int64_t old_updated=0;
    if(!current["rows"].empty()){
        const auto & row=current["rows"][0];if(!row.is_array()||row.size()<6||!row[0].is_string()||!row[1].is_number_integer()||!row[2].is_number_integer()||!row[3].is_string()||!row[4].is_string()||!row[5].is_number_integer()){error="Cozo research draft head is malformed";return false;}
        old_owner=row[0].get<std::string>();old_base=row[1].get<uint64_t>();actual=row[2].get<uint64_t>();old_uri=row[3].get<std::string>();old_fingerprint=row[4].get<std::string>();old_updated=row[5].get<int64_t>();
        if(actual==input.draft_revision&&old_owner==input.owner_session_id&&old_base==input.base_revision&&old_uri==input.payload_uri&&old_fingerprint==input.payload_fingerprint){saved=input;already_saved=true;error.clear();return true;}
    }
    if(actual!=expected_draft_revision){error="research draft revision conflict";return false;}
    const json params{{"scope_key",key},{"research_id",input.research_id},{"draft_id",input.draft_id},
        {"owner_session_id",input.owner_session_id},{"base_revision",input.base_revision},
        {"draft_revision",input.draft_revision},{"payload_uri",input.payload_uri},
        {"fingerprint",input.payload_fingerprint},{"updated_at_ms",input.updated_at_ms},
        {"expected_revision",expected_draft_revision},{"old_owner",old_owner},{"old_base",old_base},
        {"old_uri",old_uri},{"old_fingerprint",old_fingerprint},{"old_updated",old_updated}};
    const std::string guard=expected_draft_revision==0
        ? "{ ?[scope_key, research_id, draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms] <- [[$scope_key, $research_id, $draft_id, '', -1, -1, '', '', 0]] :ensure_not agent_research_drafts { scope_key, research_id, draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms } }\n"
        : "{ ?[scope_key, research_id, draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms] <- [[$scope_key, $research_id, $draft_id, $old_owner, $old_base, $expected_revision, $old_uri, $old_fingerprint, $old_updated]] :ensure agent_research_drafts { scope_key, research_id, draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms } }\n";
    const auto script=guard+"{ ?[scope_key, research_id, draft_id, owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms] <- [[$scope_key, $research_id, $draft_id, $owner_session_id, $base_revision, $draft_revision, $payload_uri, $fingerprint, $updated_at_ms]] :put agent_research_drafts { scope_key, research_id, draft_id => owner_session_id, base_revision, draft_revision, payload_uri, fingerprint, updated_at_ms } }";
    if(!run(script,params.dump(),raw,error)){if(error.find("ensure")!=std::string::npos||error.find("concurrent")!=std::string::npos)error="research draft revision conflict";return false;}
    saved=input;error.clear();return true;
}

bool common_agent_cozo_data_store::set_virtual_dataset_source(
        common_agent_virtual_dataset_source * source) {
    virtual_dataset_source_ = source;
    return true;
}

bool common_agent_cozo_data_store::authorize_investigation_source(
        const std::string & source_id, const common_agent_scope & scope, std::string & error) const {
    return virtual_dataset_source_ != nullptr && virtual_dataset_source_->authorize_source(source_id, scope, error);
}

bool common_agent_cozo_data_store::open(const std::string & path, std::string & error) {
    close();
    char * open_error = cozo_open_db("sqlite", path.c_str(), "{}", &db_id_);
    if (open_error) { error = open_error; cozo_free_str(open_error); db_id_ = -1; return false; }
    std::string relations;
    if (!run("::relations", "{}", relations, error)) { close(); return false; }
    const auto parsed = json::parse(relations, nullptr, false);
    bool tasks_present = false;
    bool rows_present = false, values_present = false, order_present = false, dataset_present = false,
        investigation_present = false, investigation_index_present = false, investigation_report_index_present = false,
        research_current_present = false, research_revisions_present = false, research_drafts_present = false,
        graph_present = false, graph_nodes_present = false, graph_edges_present = false, graph_history_present = false,
        graph_forward_present = false, graph_reverse_present = false, graph_relation_present = false;
    if (parsed.is_object() && parsed.contains("rows")) for (const auto & row : parsed["rows"]) if (row.is_array() && !row.empty() && row[0].is_string()) {
        tasks_present |= row[0] == "agent_host_tasks";
        rows_present |= row[0] == "agent_data_rows";
        values_present |= row[0] == "agent_data_values";
        order_present |= row[0] == "agent_data_row_order";
        dataset_present |= row[0] == "agent_dataset_metadata";
        investigation_present |= row[0] == "agent_investigation_current";
        investigation_index_present |= row[0] == "agent_investigation_scope_index";
        investigation_report_index_present |= row[0] == "agent_investigation_report_index";
        research_current_present |= row[0] == "agent_research_current";
        research_revisions_present |= row[0] == "agent_research_revisions";
        research_drafts_present |= row[0] == "agent_research_drafts";
        graph_present |= row[0] == "agent_context_graph";
        graph_nodes_present |= row[0] == "agent_context_node";
        graph_edges_present |= row[0] == "agent_context_edge";
        graph_history_present |= row[0] == "agent_context_history";
        graph_forward_present |= row[0] == "agent_context_edge_forward";
        graph_reverse_present |= row[0] == "agent_context_edge_reverse";
        graph_relation_present |= row[0] == "agent_context_edge_relation";
    }
    if (!tasks_present) {
        std::string ignored;
        if (!run(":create agent_host_tasks { id: String => revision: Int, payload: String }", "{}", ignored, error)) {
            close(); return false;
        }
    }
    if (!(graph_present || graph_nodes_present || graph_edges_present || graph_history_present) &&
            (graph_forward_present || graph_reverse_present || graph_relation_present)) {
        error = "Cozo context graph index exists without graph storage"; close(); return false;
    }
    if (!(graph_present || graph_nodes_present || graph_edges_present || graph_history_present)) {
        const std::string schema = R"COZO(
            { ?[scope_key, revision] <- [['__probe__', 0]] :create agent_context_graph { scope_key: String => revision: Int } }
            { ?[scope_key, id, payload] <- [['__probe__', '__probe__', '{}']] :create agent_context_node { scope_key: String, id: String => payload: String } }
            { ?[scope_key, id, payload] <- [['__probe__', '__probe__', '{}']] :create agent_context_edge { scope_key: String, id: String => payload: String } }
            { ?[scope_key, revision, id, payload] <- [['__probe__', 0, '__probe__', '{}']] :create agent_context_history { scope_key: String, revision: Int, id: String => payload: String } }
            { ?[scope_key] <- [['__probe__']] :delete agent_context_graph { scope_key } }
            { ?[scope_key, id] <- [['__probe__', '__probe__']] :delete agent_context_node { scope_key, id } }
            { ?[scope_key, id] <- [['__probe__', '__probe__']] :delete agent_context_edge { scope_key, id } }
            { ?[scope_key, revision, id] <- [['__probe__', 0, '__probe__']] :delete agent_context_history { scope_key, revision, id } }
        )COZO";
        std::string ignored;
        if (!run(schema, "{}", ignored, error)) { close(); return false; }
    } else if (!(graph_present && graph_nodes_present && graph_edges_present && graph_history_present)) {
        error = "Cozo context graph schema is incomplete"; close(); return false;
    }
    if (!(graph_forward_present || graph_reverse_present || graph_relation_present)) {
        std::string raw;
        if (!run("?[scope_key, id, payload] := *agent_context_edge[scope_key, id, payload]", "{}", raw, error)) { close(); return false; }
        const auto rows = json::parse(raw, nullptr, false);
        if (!rows.is_object() || !rows.contains("rows") || !rows["rows"].is_array()) { error = "context graph index migration could not read edges"; close(); return false; }
        json forward = json::array(), reverse = json::array(), relations_index = json::array();
        try {
            for (const auto & row : rows["rows"]) {
                if (!row.is_array() || row.size() != 3 || !row[0].is_string() || !row[1].is_string() || !row[2].is_string()) throw std::runtime_error("invalid edge row");
                const auto edge = json::parse(row[2].get<std::string>());
                const auto a = edge.at("from").get<std::string>(), b = edge.at("to").get<std::string>(), rel = edge.at("relation").get<std::string>();
                if (a.empty() || b.empty() || rel.empty() || edge.at("id") != row[1]) throw std::runtime_error("invalid edge payload");
                forward.push_back({row[0], a, rel, b, row[1]}); reverse.push_back({row[0], b, rel, a, row[1]});
                relations_index.push_back({row[0], rel, a, b, row[1]});
            }
        } catch (const std::exception &) { error = "context graph index migration encountered malformed data"; close(); return false; }
        const auto params = json{{"forward",forward},{"reverse",reverse},{"relations",relations_index}}.dump();
        const std::string migration = R"COZO(
            { ?[scope_key, from_id, relation, to_id, id] <- [['__probe__','__probe__','__probe__','__probe__','__probe__']] :create agent_context_edge_forward { scope_key: String, from_id: String, relation: String, to_id: String, id: String } }
            { ?[scope_key, to_id, relation, from_id, id] <- [['__probe__','__probe__','__probe__','__probe__','__probe__']] :create agent_context_edge_reverse { scope_key: String, to_id: String, relation: String, from_id: String, id: String } }
            { ?[scope_key, relation, from_id, to_id, id] <- [['__probe__','__probe__','__probe__','__probe__','__probe__']] :create agent_context_edge_relation { scope_key: String, relation: String, from_id: String, to_id: String, id: String } }
            { ?[scope_key, from_id, relation, to_id, id] <- [['__probe__','__probe__','__probe__','__probe__','__probe__']] :delete agent_context_edge_forward { scope_key, from_id, relation, to_id, id } }
            { ?[scope_key, to_id, relation, from_id, id] <- [['__probe__','__probe__','__probe__','__probe__','__probe__']] :delete agent_context_edge_reverse { scope_key, to_id, relation, from_id, id } }
            { ?[scope_key, relation, from_id, to_id, id] <- [['__probe__','__probe__','__probe__','__probe__','__probe__']] :delete agent_context_edge_relation { scope_key, relation, from_id, to_id, id } }
            { ?[scope_key, from_id, relation, to_id, id] <- $forward :put agent_context_edge_forward { scope_key, from_id, relation, to_id, id } }
            { ?[scope_key, to_id, relation, from_id, id] <- $reverse :put agent_context_edge_reverse { scope_key, to_id, relation, from_id, id } }
            { ?[scope_key, relation, from_id, to_id, id] <- $relations :put agent_context_edge_relation { scope_key, relation, from_id, to_id, id } }
        )COZO";
        std::string ignored;
        if (!run(migration, params, ignored, error)) { close(); return false; }
    } else if (!(graph_forward_present && graph_reverse_present && graph_relation_present)) {
        error = "Cozo context graph search index schema is incomplete"; close(); return false;
    }
    if (!rows_present) { std::string ignored; if (!run(agent_cozo_schema_script(), "{}", ignored, error)) { close(); return false; } }
    else if (!values_present) { std::string ignored; if (!run(agent_cozo_values_schema_script(), "{}", ignored, error)) { close(); return false; } }
    if (rows_present && !order_present) { std::string ignored; if (!run(agent_cozo_order_schema_script(), "{}", ignored, error)) { close(); return false; } }
    if (rows_present && !order_present) {
        std::string raw;
        if (!run("?[dataset, row_id] := *agent_data_rows[dataset, row_id, row_json]", "{}", raw, error)) { close(); return false; }
        const auto existing = json::parse(raw, nullptr, false);
        if (!existing.is_object() || !existing.contains("rows")) { error = "Cozo row-order migration returned invalid rows"; close(); return false; }
        std::map<std::string, int64_t> next_sequence;
        json order_rows = json::array();
        for (const auto & row : existing["rows"]) if (row.is_array() && row.size() >= 2 && row[0].is_string() && row[1].is_string()) {
            const auto dataset = row[0].get<std::string>();
            order_rows.push_back({dataset, row[1].get<std::string>(), ++next_sequence[dataset]});
        }
        if (!order_rows.empty() && !run("?[dataset, row_id, row_seq] <- $rows :put agent_data_row_order { dataset, row_id => row_seq }", json({{"rows", order_rows}}).dump(), raw, error)) { close(); return false; }
    }
    if (!dataset_present) { std::string ignored; if (!run(agent_cozo_dataset_schema_script(), "{}", ignored, error)) { close(); return false; } }
    if (!investigation_present) {
        std::string ignored;
        if (!run(agent_cozo_investigation_schema_script(), "{}", ignored, error)) { close(); return false; }
    } else if (!investigation_index_present) {
        std::string ignored, raw_cases;
        if (!run(agent_cozo_investigation_scope_index_schema_script(), "{}", ignored, error) ||
                !run("?[payload, revision_uri] := *agent_investigation_current[case_key, revision, payload, revision_uri]", "{}", raw_cases, error)) {
            close(); return false;
        }
        const auto existing = json::parse(raw_cases, nullptr, false);
        if (!existing.is_object() || !existing.contains("rows") || !existing["rows"].is_array()) {
            error = "Cozo investigation case index migration returned invalid rows"; close(); return false;
        }
        json index_rows = json::array();
        for (const auto & row : existing["rows"]) {
            if (!row.is_array() || row.size() < 2 || !row[0].is_string() || !row[1].is_string()) {
                error = "Cozo investigation case index migration found a malformed case"; close(); return false;
            }
            common_investigation_case_revision item;
            if (!common_investigation_case_from_json(json::parse(row[0].get<std::string>(), nullptr, false), item, error)) {
                close(); return false;
            }
            index_rows.push_back({investigation_scope_key(item.scope), item.case_id, item.revision,
                item.title, item.question, item.source_id, item.window_start_ms, item.window_end_ms,
                row[1].get<std::string>()});
        }
        if (!index_rows.empty() && !run("?[scope_key, case_id, revision, title, question, source_id, window_start_ms, window_end_ms, revision_uri] <- $rows :put agent_investigation_scope_index { scope_key, case_id => revision, title, question, source_id, window_start_ms, window_end_ms, revision_uri }",
                json{{"rows", index_rows}}.dump(), ignored, error)) { close(); return false; }
    }
    if (!research_current_present && !research_revisions_present && !research_drafts_present) {
        std::string ignored;
        if (!run(agent_cozo_research_schema_script(), "{}", ignored, error)) { close(); return false; }
    } else if (!(research_current_present && research_revisions_present && research_drafts_present)) {
        error = "Cozo research workspace schema is incomplete";
        close(); return false;
    }
    if (investigation_present && !investigation_report_index_present) {
        std::string ignored;
        if (!run(agent_cozo_investigation_report_index_schema_script(), "{}", ignored, error)) { close(); return false; }
    }
    return true;
}

void common_agent_cozo_data_store::close() { if (db_id_ >= 0) { cozo_close_db(db_id_); db_id_ = -1; } }

namespace {
std::string context_graph_scope_key(const common_agent_scope & scope) {
    return json{{"namespace_id", scope.namespace_id}, {"project_id", scope.project_id}}.dump();
}
json context_graph_node_json(const common_context_graph_node & node) {
    json observations = json::array();
    for (const auto & o : node.observations) observations.push_back({{"path", o.path}, {"line", o.line},
        {"source_revision", o.source_revision}, {"source_ref", o.source_ref}, {"sources", o.sources}});
    json descriptions = json::array();
    for (const auto & d : node.descriptions) descriptions.push_back({{"text", d.text}, {"source", d.source},
        {"source_revision", d.source_revision}, {"evidence_refs", d.evidence_refs}, {"sources", d.sources}});
    return {{"id", node.id}, {"kind", node.kind}, {"name", node.name}, {"path", node.path},
        {"line", node.line}, {"source_revision", node.source_revision}, {"source_ref", node.source_ref},
        {"symbol_key", node.symbol_key}, {"project_source_id", node.project_source_id}, {"observations", observations}, {"descriptions", descriptions}, {"sources", node.sources}};
}
json context_graph_edge_json(const common_context_graph_edge & edge) {
    json assertions = json::array();
    for (const auto & a : edge.assertions) assertions.push_back({{"source", a.source}, {"rationale", a.rationale},
        {"evidence_refs", a.evidence_refs}, {"source_revision", a.source_revision}, {"sources", a.sources}});
    return {{"id", edge.id}, {"from", edge.from}, {"to", edge.to}, {"relation", edge.relation},
        {"status", edge.status}, {"source", edge.source}, {"rationale", edge.rationale},
        {"evidence_refs", edge.evidence_refs}, {"source_revision", edge.source_revision}, {"version", edge.version},
        {"retraction_rationale", edge.retraction_rationale}, {"assertions", assertions}};
}
}

bool common_agent_cozo_data_store::load_context_graph(const common_agent_scope & scope,
        common_context_graph_state & out, std::string & error) {
    out = {};
    if (scope.namespace_id.empty() || scope.project_id.empty()) { error = "context graph requires a namespace and project"; return false; }
    const auto params = json{{"scope_key", context_graph_scope_key(scope)}}.dump();
    std::string raw;
    if (!run("?[revision] := *agent_context_graph[$scope_key, revision]", params, raw, error)) return false;
    const auto meta = json::parse(raw, nullptr, false);
    if (!meta.is_object() || !meta.contains("rows") || !meta["rows"].is_array() || meta["rows"].size() > 1) { error = "context graph metadata is invalid"; return false; }
    if (!meta["rows"].empty()) {
        if (!meta["rows"][0].is_array() || meta["rows"][0].empty() || !meta["rows"][0][0].is_number_unsigned()) { error = "context graph revision is invalid"; return false; }
        out.revision = meta["rows"][0][0].get<uint64_t>();
    }
    try {
        for (const auto & table : {"agent_context_node", "agent_context_edge"}) {
            const std::string query = "?[payload] := *" + std::string(table) + "[$scope_key, id, payload]";
            if (!run(query, params, raw, error)) return false;
            const auto response = json::parse(raw, nullptr, false);
            if (!response.is_object() || !response.contains("rows") || !response["rows"].is_array() || response["rows"].size() > 4096) { error = "context graph rows are invalid or exceed limits"; return false; }
            for (const auto & row : response["rows"]) {
                if (!row.is_array() || row.empty() || !row[0].is_string()) { error = "context graph row is invalid"; return false; }
                const auto item = json::parse(row[0].get<std::string>());
                if (std::string(table) == "agent_context_node") {
                    common_context_graph_node node;
                    node.id = item.at("id").get<std::string>(); node.kind = item.at("kind").get<std::string>();
                    node.name = item.at("name").get<std::string>(); node.path = item.value("path", std::string{});
                    node.line = item.value("line", int64_t(0)); node.source_revision = item.value("source_revision", std::string{});
                    node.source_ref = item.value("source_ref", std::string{});
                    node.symbol_key = item.value("symbol_key", std::string{});
                    node.project_source_id = item.value("project_source_id", std::string{});
                    node.sources = item.value("sources", std::vector<common_source_reference>{});
                    if (item.contains("observations")) for (const auto & o : item.at("observations"))
                        node.observations.push_back({o.at("path").get<std::string>(), o.at("line").get<int64_t>(),
                            o.at("source_revision").get<std::string>(), o.at("source_ref").get<std::string>(), o.value("sources", std::vector<common_source_reference>{})});
                    if (item.contains("descriptions")) for (const auto & d : item.at("descriptions"))
                        node.descriptions.push_back({d.at("text").get<std::string>(), d.at("source").get<std::string>(),
                            d.at("source_revision").get<std::string>(), d.at("evidence_refs").get<std::vector<std::string>>(), d.value("sources", std::vector<common_source_reference>{})});
                    out.nodes.push_back(std::move(node));
                } else {
                    common_context_graph_edge edge;
                    edge.id = item.at("id").get<std::string>(); edge.from = item.at("from").get<std::string>();
                    edge.to = item.at("to").get<std::string>(); edge.relation = item.at("relation").get<std::string>();
                    edge.status = item.at("status").get<std::string>(); edge.source = item.at("source").get<std::string>();
                    edge.rationale = item.value("rationale", std::string{}); edge.evidence_refs = item.value("evidence_refs", std::vector<std::string>{});
                    edge.source_revision = item.value("source_revision", std::string{}); edge.version = item.value("version", uint64_t(1));
                    edge.retraction_rationale = item.value("retraction_rationale", std::string{});
                    if (item.contains("assertions")) for (const auto & a : item.at("assertions"))
                        edge.assertions.push_back({a.at("source").get<std::string>(), a.at("rationale").get<std::string>(),
                            a.at("evidence_refs").get<std::vector<std::string>>(), a.at("source_revision").get<std::string>(), a.value("sources", std::vector<common_source_reference>{})});
                    out.edges.push_back(std::move(edge));
                }
            }
        }
    } catch (const std::exception &) { error = "context graph payload is malformed"; return false; }
    error.clear(); return true;
}

bool common_agent_cozo_data_store::get_context_graph(const common_agent_scope & scope,
        common_context_graph_state & out, std::string & error) {
    std::lock_guard<std::mutex> guard(graph_mutex_);
    return load_context_graph(scope, out, error);
}

bool common_agent_cozo_data_store::find_context_graph_edges(const common_agent_scope & scope, uint64_t revision,
        const std::string & from, const std::string & relation, const std::string & to,
        std::vector<std::string> & ids, std::string & error) {
    std::lock_guard<std::mutex> guard(graph_mutex_);
    if (scope.namespace_id.empty() || scope.project_id.empty()) { error = "context graph requires a namespace and project"; return false; }
    const auto key = context_graph_scope_key(scope);
    const auto params = json{{"scope",key},{"from",from},{"relation",relation},{"to",to}}.dump();
    std::string query;
    if (!from.empty()) query = "?[id] := *agent_context_edge_forward[$scope, $from, relation, to_id, id]";
    else if (!to.empty()) query = "?[id] := *agent_context_edge_reverse[$scope, $to, relation, from_id, id]";
    else if (!relation.empty()) query = "?[id] := *agent_context_edge_relation[$scope, $relation, from_id, to_id, id]";
    else query = "?[id] := *agent_context_edge_forward[$scope, from_id, relation, to_id, id]";
    if (!relation.empty() && (!from.empty() || !to.empty())) query += ", relation = $relation";
    if (!to.empty() && !from.empty()) query += ", to_id = $to";
    std::string raw;
    if (!run(query, params, raw, error)) return false;
    const auto response = json::parse(raw, nullptr, false);
    if (!response.is_object() || !response.contains("rows") || !response["rows"].is_array() || response["rows"].size() > 4096) {
        error = "context graph search index is invalid"; return false;
    }
    ids.clear();
    for (const auto & row : response["rows"]) {
        if (!row.is_array() || row.size() != 1 || !row[0].is_string()) { error = "invalid graph search index row"; return false; }
        ids.push_back(row[0].get<std::string>());
    }
    if (!run("?[revision] := *agent_context_graph[$scope, revision]", json{{"scope", key}}.dump(), raw, error)) return false;
    const auto metadata = json::parse(raw, nullptr, false);
    if (!metadata.is_object() || !metadata.contains("rows") || !metadata["rows"].is_array() || metadata["rows"].size() > 1 ||
            (metadata["rows"].empty() ? revision != 0 : !metadata["rows"][0].is_array() || metadata["rows"][0].size() != 1 ||
                !metadata["rows"][0][0].is_number_unsigned() || metadata["rows"][0][0].get<uint64_t>() != revision)) {
        error = "context graph revision conflict"; return false;
    }
    error.clear(); return true;
}

common_agent_publication_status common_agent_cozo_data_store::publish_context_graph(
        const common_agent_scope & scope, uint64_t expected, const common_context_graph_state & input,
        common_context_graph_state & out, std::string & error) {
    std::lock_guard<std::mutex> guard(graph_mutex_);
    common_context_graph_state current;
    if (!load_context_graph(scope, current, error)) return common_agent_publication_status::storage_error;
    if (current.revision != expected) { error = "context graph revision conflict"; return common_agent_publication_status::conflict; }
    if (input.revision != expected + 1 || input.nodes.size() > 4096 || input.edges.size() > 4096) {
        error = "context graph revision or size is invalid"; return common_agent_publication_status::invalid;
    }
    std::set<std::string> node_ids, edge_ids;
    for (const auto & node : input.nodes) {
        if (!common_source_references_valid(node.sources) || node.id.empty() || node.id.size() > 256 || node.name.empty() || node.name.size() > 512 ||
                node.path.size() > 512 || node.line < 0 || node.source_revision.size() > 256 || node.source_ref.size() > 512 ||
                node.project_source_id.size() > 128 || node.symbol_key.size() > 512 || (node.kind != "symbol" && !node.symbol_key.empty()) ||
                (!node.observations.empty() && (node.kind != "symbol" || node.symbol_key.empty())) ||
                node.observations.size() > 256 || !node_ids.insert(node.id).second ||
                ((node.kind == "actor" || node.kind == "claim" || node.kind == "event" || node.kind == "plan") && node.source_ref.empty()) ||
                (node.kind != "file" && node.kind != "symbol" && node.kind != "component" && node.kind != "memory" && node.kind != "resource" &&
                 node.kind != "actor" && node.kind != "claim" && node.kind != "event" && node.kind != "plan")) {
            error = "context graph node is invalid"; return common_agent_publication_status::invalid;
        }
        for (const auto & o : node.observations) if (!common_source_references_valid(o.sources) || o.path.size() > 512 || o.line < 0 || o.source_revision.size() > 256 || o.source_ref.size() > 512) {
            error = "context graph observation is invalid"; return common_agent_publication_status::invalid;
        }
        if (node.descriptions.size() > 64) { error = "too many graph descriptions"; return common_agent_publication_status::invalid; }
        for (const auto & d : node.descriptions) {
            if (!common_source_references_valid(d.sources) || d.text.empty() || d.text.size() > common_context_graph_description_max_bytes || d.text.find('\0') != std::string::npos || d.source != "model" ||
                    d.source_revision.size() > 256 || d.evidence_refs.size() > 16) {
                error = "context graph description is invalid"; return common_agent_publication_status::invalid;
            }
            for (const auto & ref : d.evidence_refs) if (ref.empty() || ref.size() > 512) {
                error = "context graph description evidence is invalid"; return common_agent_publication_status::invalid;
            }
        }
    }
    for (const auto & previous : current.nodes) {
        const auto found = std::find_if(input.nodes.begin(), input.nodes.end(), [&](const auto & n) { return n.id == previous.id; });
        if (found == input.nodes.end()) {
            error = "existing graph nodes cannot be removed or silently changed"; return common_agent_publication_status::invalid;
        }
        auto allowed = previous;
        if (found->observations.size() < previous.observations.size() ||
                !std::equal(previous.observations.begin(), previous.observations.end(), found->observations.begin(), [](const auto & a, const auto & b) {
                    return a.path == b.path && a.line == b.line && a.source_revision == b.source_revision && a.source_ref == b.source_ref && a.sources == b.sources;
                })) { error = "graph observations cannot be removed or changed"; return common_agent_publication_status::invalid; }
        if (found->sources.size() < previous.sources.size() ||
                !std::equal(previous.sources.begin(), previous.sources.end(), found->sources.begin())) {
            error = "graph node sources cannot be removed or changed"; return common_agent_publication_status::invalid;
        }
        allowed.sources = found->sources;
        allowed.observations = found->observations;
        if (found->descriptions.size() < previous.descriptions.size() ||
                !std::equal(previous.descriptions.begin(), previous.descriptions.end(), found->descriptions.begin(), [](const auto & a, const auto & b) {
                    return a.text == b.text && a.source == b.source && a.source_revision == b.source_revision && a.evidence_refs == b.evidence_refs && a.sources == b.sources;
                })) { error = "graph descriptions cannot be removed or changed"; return common_agent_publication_status::invalid; }
        allowed.descriptions = found->descriptions;
        if (context_graph_node_json(*found) != context_graph_node_json(allowed)) {
            error = "existing graph node identity cannot be changed"; return common_agent_publication_status::invalid;
        }
    }
    for (const auto & edge : input.edges) {
        if (edge.id.empty() || edge.id.size() > 256 || !edge_ids.insert(edge.id).second ||
                !node_ids.count(edge.from) || !node_ids.count(edge.to) || edge.rationale.empty() || edge.rationale.size() > 512 ||
                edge.source != "model" || (edge.status != "proposed" && edge.status != "retraction_proposed") ||
                edge.relation.empty() || edge.relation.size() > 64 || edge.relation.find('\0') != std::string::npos ||
                edge.evidence_refs.size() > 16 || edge.source_revision.size() > 256 || edge.retraction_rationale.size() > 512 ||
                (edge.status == "proposed" && !edge.retraction_rationale.empty()) || edge.assertions.size() > 64 || edge.version == 0) {
            error = "context graph edge is invalid"; return common_agent_publication_status::invalid;
        }
        for (const auto & ref : edge.evidence_refs) if (ref.empty() || ref.size() > 512) {
            error = "context graph evidence reference is invalid"; return common_agent_publication_status::invalid;
        }
        for (const auto & a : edge.assertions) {
            if (!common_source_references_valid(a.sources) || a.source != "model" || a.rationale.empty() || a.rationale.size() > 512 || a.source_revision.size() > 256 || a.evidence_refs.size() > 16 ||
                    std::any_of(a.evidence_refs.begin(), a.evidence_refs.end(), [](const auto & ref) { return ref.empty() || ref.size() > 512; })) {
                error = "context graph assertion is invalid"; return common_agent_publication_status::invalid;
            }
        }
        const auto previous = std::find_if(current.edges.begin(), current.edges.end(), [&](const auto & e) { return e.id == edge.id; });
        if (previous == current.edges.end() && (edge.version != 1 || edge.status != "proposed")) {
            error = "new graph edges must begin as proposals"; return common_agent_publication_status::invalid;
        }
    }
    for (const auto & previous : current.edges) {
        const auto found = std::find_if(input.edges.begin(), input.edges.end(), [&](const auto & e) { return e.id == previous.id; });
        if (found == input.edges.end()) { error = "graph history cannot be deleted"; return common_agent_publication_status::invalid; }
        if (context_graph_edge_json(*found) != context_graph_edge_json(previous)) {
            auto allowed = previous;
            const bool append = previous.status == "proposed" && found->status == "proposed" && found->assertions.size() == previous.assertions.size() + 1;
            if (append) allowed.assertions.push_back(found->assertions.back());
            else { allowed.status = "retraction_proposed"; allowed.retraction_rationale = found->retraction_rationale; }
            ++allowed.version;
            if (previous.status != "proposed" || (!append && found->retraction_rationale.empty()) || context_graph_edge_json(*found) != context_graph_edge_json(allowed)) {
                error = "unsupported graph edge update"; return common_agent_publication_status::invalid;
            }
        }
    }
    const auto key = context_graph_scope_key(scope);
    json nodes = json::array(), edges = json::array(), history = json::array();
    json forward = json::array(), reverse = json::array(), relations_index = json::array();
    for (const auto & node : input.nodes) {
        const auto payload = context_graph_node_json(node).dump();
        nodes.push_back({key, node.id, payload});
        const auto prior = std::find_if(current.nodes.begin(), current.nodes.end(), [&](const auto & value) { return value.id == node.id; });
        if (prior == current.nodes.end() || context_graph_node_json(*prior) != context_graph_node_json(node))
            history.push_back({key, input.revision, node.id, payload});
    }
    for (const auto & edge : input.edges) {
        const auto payload = context_graph_edge_json(edge).dump();
        edges.push_back({key, edge.id, payload});
        forward.push_back({key, edge.from, edge.relation, edge.to, edge.id});
        reverse.push_back({key, edge.to, edge.relation, edge.from, edge.id});
        relations_index.push_back({key, edge.relation, edge.from, edge.to, edge.id});
        const auto prior = std::find_if(current.edges.begin(), current.edges.end(), [&](const auto & value) { return value.id == edge.id; });
        if (prior == current.edges.end() || context_graph_edge_json(*prior) != context_graph_edge_json(edge))
            history.push_back({key, input.revision, edge.id, payload});
    }
    const auto params = json{{"metadata", json::array({json::array({key, input.revision})})},
        {"nodes", nodes}, {"edges", edges}, {"history", history}, {"forward",forward}, {"reverse",reverse},
        {"relations",relations_index}, {"scope_key", key}, {"expected", expected}}.dump();
    const std::string revision_guard = expected == 0
        ? "{ ?[scope_key, revision] <- [[$scope_key, -1]] :ensure_not agent_context_graph { scope_key, revision } }\n"
        : "{ ?[scope_key, revision] <- [[$scope_key, $expected]] :ensure agent_context_graph { scope_key, revision } }\n";
    const std::string script = revision_guard + R"COZO(
        { ?[scope_key, revision] <- $metadata :put agent_context_graph { scope_key => revision } }
        { ?[scope_key, id, payload] <- $nodes :put agent_context_node { scope_key, id => payload } }
        { ?[scope_key, id, payload] <- $edges :put agent_context_edge { scope_key, id => payload } }
        { ?[scope_key, from_id, relation, to_id, id] <- $forward :put agent_context_edge_forward { scope_key, from_id, relation, to_id, id } }
        { ?[scope_key, to_id, relation, from_id, id] <- $reverse :put agent_context_edge_reverse { scope_key, to_id, relation, from_id, id } }
        { ?[scope_key, relation, from_id, to_id, id] <- $relations :put agent_context_edge_relation { scope_key, relation, from_id, to_id, id } }
        { ?[scope_key, revision, id, payload] <- $history :put agent_context_history { scope_key, revision, id => payload } }
    )COZO";
    std::string ignored;
    if (!run(script, params, ignored, error)) {
        const auto diagnostic = json::parse(ignored, nullptr, false);
        if (diagnostic.is_object() && diagnostic.value("code", std::string{}) == "transact::assertion_failure") {
            error = "context graph revision conflict"; return common_agent_publication_status::conflict;
        }
        return common_agent_publication_status::storage_error;
    }
    out = input; error.clear(); return common_agent_publication_status::published;
}

bool common_agent_cozo_data_store::put_row(const std::string & dataset, const std::string & row_id, const std::string & row_json, std::string & error) {
    const auto parsed = json::parse(row_json, nullptr, false);
    if (!parsed.is_object() || dataset.empty() || row_id.empty()) { error = "data row requires dataset, row id and JSON object"; return false; }
    const json params = {{"dataset", dataset}, {"row_id", row_id}, {"row_json", row_json}};
    std::string result;
    if (!run("?[dataset, row_id, row_json] <- [[$dataset, $row_id, $row_json]] :put agent_data_rows { dataset, row_id => row_json }", params.dump(), result, error)) return false;
    std::string order_raw;
    if (!run("?[row_seq] := *agent_data_row_order[$dataset, $row_id, row_seq]", json({{"dataset", dataset}, {"row_id", row_id}}).dump(), order_raw, error)) return false;
    const auto existing_order = json::parse(order_raw, nullptr, false);
    if (!existing_order.is_object() || !existing_order.contains("rows")) { error = "Cozo row-order query returned invalid rows"; return false; }
    if (existing_order["rows"].empty()) {
        std::string max_raw;
        if (!run("?[max(row_seq)] := *agent_data_row_order[$dataset, row_id, row_seq]", json({{"dataset", dataset}}).dump(), max_raw, error)) return false;
        const auto maximum = json::parse(max_raw, nullptr, false);
        int64_t next_sequence = 1;
        if (maximum.is_object() && maximum.contains("rows") && !maximum["rows"].empty() && !maximum["rows"][0].empty() && maximum["rows"][0][0].is_number()) next_sequence += maximum["rows"][0][0].get<int64_t>();
        if (!run("?[dataset, row_id, row_seq] <- [[$dataset, $row_id, $row_seq]] :put agent_data_row_order { dataset, row_id => row_seq }", json({{"dataset", dataset}, {"row_id", row_id}, {"row_seq", next_sequence}}).dump(), result, error)) return false;
    }
    const auto values = agent_cozo_encode_row_values(dataset, row_id, parsed);
    if (!values.empty() && !run("?[dataset, row_id, field, value_kind, value_text, value_number] <- $rows :put agent_data_values { dataset, row_id, field => value_kind, value_text, value_number }", json({{"rows", values}}).dump(), result, error)) return false;
    return true;
}

bool common_agent_cozo_data_store::put_rows(
        const std::string & dataset,
        const std::vector<std::pair<std::string, std::string>> & rows,
        std::string & error) {
    if (dataset.empty()) { error = "data row batch requires a dataset"; return false; }
    if (rows.empty()) { error.clear(); return true; }
    std::string order_raw;
    if (!run("?[row_id, row_seq] := *agent_data_row_order[$dataset, row_id, row_seq]",
            json({{"dataset", dataset}}).dump(), order_raw, error)) return false;
    const auto order = json::parse(order_raw, nullptr, false);
    if (!order.is_object() || !order.contains("rows") || !order["rows"].is_array()) {
        error = "Cozo row-order query returned invalid rows"; return false;
    }
    std::map<std::string, int64_t> sequences;
    int64_t next_sequence = 1;
    for (const auto & record : order["rows"]) {
        if (record.is_array() && record.size() == 2 && record[0].is_string() && record[1].is_number_integer()) {
            sequences[record[0].get<std::string>()] = record[1].get<int64_t>();
            next_sequence = std::max(next_sequence, record[1].get<int64_t>() + 1);
        }
    }
    json data_rows = json::array();
    json order_rows = json::array();
    json value_rows = json::array();
    std::set<std::string> seen;
    for (const auto & item : rows) {
        const auto parsed = json::parse(item.second, nullptr, false);
        if (item.first.empty() || !parsed.is_object() || !seen.insert(item.first).second) {
            error = "data row batch contains an invalid or duplicate row"; return false;
        }
        data_rows.push_back({dataset, item.first, item.second});
        auto sequence = sequences.find(item.first);
        if (sequence == sequences.end()) {
            order_rows.push_back({dataset, item.first, next_sequence++});
        }
        const auto encoded = agent_cozo_encode_row_values(dataset, item.first, parsed);
        for (const auto & value : encoded) value_rows.push_back(value);
    }
    std::string result;
    if (!run("?[dataset, row_id, row_json] <- $rows :put agent_data_rows { dataset, row_id => row_json }",
            json({{"rows", data_rows}}).dump(), result, error)) return false;
    if (!order_rows.empty() && !run("?[dataset, row_id, row_seq] <- $rows :put agent_data_row_order { dataset, row_id => row_seq }",
            json({{"rows", order_rows}}).dump(), result, error)) return false;
    if (!value_rows.empty() && !run("?[dataset, row_id, field, value_kind, value_text, value_number] <- $rows :put agent_data_values { dataset, row_id, field => value_kind, value_text, value_number }",
            json({{"rows", value_rows}}).dump(), result, error)) return false;
    error.clear();
    return true;
}

bool common_agent_cozo_data_store::put_dataset_descriptor(
        const common_agent_dataset_descriptor & descriptor,
        std::string & error) {
    if (!validate_common_agent_dataset_descriptor(descriptor, common_agent_dataset_limits{}, error)) return false;
    json columns = json::array();
    for (const auto & column : descriptor.columns) columns.push_back({
        {"name", column.name}, {"type", common_agent_dataset_column_type_name(column.type)},
        {"nullable", column.nullable}});
    const json value = {
        {"uri", descriptor.ref.uri}, {"name", descriptor.ref.name},
        {"row_count", descriptor.ref.row_count}, {"column_count", descriptor.ref.column_count},
        {"source_resource_uri", descriptor.ref.source_resource_uri},
        {"source_representation", descriptor.ref.source_representation},
        {"source_provider", descriptor.ref.source_provider},
        {"source_operation", descriptor.ref.source_operation},
        {"source_request_json", descriptor.ref.source_request_json},
        {"retrieved_at", descriptor.ref.retrieved_at},
        {"content_hash", descriptor.ref.content_hash},
        {"storage_mode", common_agent_dataset_storage_mode_name(descriptor.ref.storage_mode)},
        {"count_kind", common_agent_dataset_count_kind_name(descriptor.ref.count_kind)},
        {"capabilities", descriptor.capabilities},
        {"read_context_id", descriptor.read_context_id},
        {"columns", columns}, {"source_workbook_name", descriptor.source_workbook_name},
        {"source_sheet_name", descriptor.source_sheet_name},
        {"source_sheet_index", descriptor.source_sheet_index ? json(*descriptor.source_sheet_index) : json()},
        {"source_range", descriptor.source_range}, {"source_object", descriptor.source_object},
        {"import_processor_id", descriptor.import_processor_id},
        {"import_processor_version", descriptor.import_processor_version},
        {"origin_kind", descriptor.origin.kind},
        {"origin_source_representation_uri", descriptor.origin.source_representation_uri},
        {"origin_source_node_id", descriptor.origin.source_node_id},
        {"origin_table_index", descriptor.origin.table_index},
        {"origin_section_path", descriptor.origin.section_path},
        {"origin_caption", descriptor.origin.caption},
        {"origin_notes", descriptor.origin.notes},
        {"origin_header_mode", common_agent_table_header_mode_name(descriptor.origin.header_mode)},
        {"origin_header_confidence", descriptor.origin.header_confidence},
        {"origin_header_reason", descriptor.origin.header_reason},
        {"parent_dataset_uris", descriptor.lineage.parent_dataset_uris},
        {"operation", descriptor.lineage.operation},
        {"operation_summary", descriptor.lineage.operation_summary},
    };
    std::string result;
    return run("?[dataset_uri, descriptor_json] <- [[$dataset_uri, $descriptor_json]] :put agent_dataset_metadata { dataset_uri => descriptor_json }",
        json({{"dataset_uri", descriptor.ref.uri}, {"descriptor_json", value.dump()}}).dump(), result, error);
}

bool common_agent_cozo_data_store::get_dataset_descriptor(
        const std::string & dataset_uri,
        common_agent_dataset_descriptor & descriptor,
        std::string & error) {
    descriptor = {};
    if (dataset_uri.empty()) { error = "dataset uri must not be empty"; return false; }
    std::string raw;
    if (!run("?[descriptor_json] := *agent_dataset_metadata[$dataset_uri, descriptor_json]",
            json({{"dataset_uri", dataset_uri}}).dump(), raw, error)) return false;
    const auto result = json::parse(raw, nullptr, false);
    if (!result.is_object() || !result.contains("rows") || result["rows"].empty() ||
            !result["rows"][0].is_array() || result["rows"][0].empty()) {
        error = "dataset descriptor was not found";
        return false;
    }
    const auto value = json::parse(result["rows"][0][0].get<std::string>(), nullptr, false);
    if (!value.is_object()) { error = "dataset descriptor is invalid"; return false; }
    descriptor.ref.uri = value.value("uri", dataset_uri);
    descriptor.ref.name = value.value("name", std::string());
    descriptor.ref.row_count = value.value("row_count", size_t(0));
    descriptor.ref.column_count = value.value("column_count", size_t(0));
    descriptor.ref.source_resource_uri = value.value("source_resource_uri", std::string());
    descriptor.ref.source_representation = value.value("source_representation", std::string());
    descriptor.ref.source_provider = value.value("source_provider", std::string());
    descriptor.ref.source_operation = value.value("source_operation", std::string());
    descriptor.ref.source_request_json = value.value("source_request_json", std::string());
    descriptor.ref.retrieved_at = value.value("retrieved_at", int64_t(0));
    descriptor.ref.content_hash = value.value("content_hash", std::string());
    const auto storage_mode = value.value("storage_mode", std::string("materialized"));
    if (storage_mode == "virtual") descriptor.ref.storage_mode = common_agent_dataset_storage_mode::virtual_;
    else if (storage_mode == "materialized") descriptor.ref.storage_mode = common_agent_dataset_storage_mode::materialized;
    else { error = "dataset storage mode is invalid"; return false; }
    const auto count_kind = value.value("count_kind", std::string("exact"));
    if (count_kind == "estimated") descriptor.ref.count_kind = common_agent_dataset_count_kind::estimated;
    else if (count_kind == "unknown") descriptor.ref.count_kind = common_agent_dataset_count_kind::unknown;
    else if (count_kind == "exact") descriptor.ref.count_kind = common_agent_dataset_count_kind::exact;
    else { error = "dataset count kind is invalid"; return false; }
    descriptor.capabilities = value.value("capabilities", std::vector<std::string>{});
    descriptor.read_context_id = value.value("read_context_id", std::string{});
    for (const auto & column : value.value("columns", json::array())) if (column.is_object()) {
        const auto type = column.value("type", std::string("unknown"));
        common_agent_dataset_column_type column_type = common_agent_dataset_column_type::unknown;
        for (int i = 0; i <= static_cast<int>(common_agent_dataset_column_type::unknown); ++i) {
            const auto candidate = static_cast<common_agent_dataset_column_type>(i);
            if (type == common_agent_dataset_column_type_name(candidate)) { column_type = candidate; break; }
        }
        descriptor.columns.push_back({column.value("name", std::string()), column_type, column.value("nullable", true)});
    }
    descriptor.source_workbook_name = value.value("source_workbook_name", std::string());
    descriptor.source_sheet_name = value.value("source_sheet_name", std::string());
    if (value.contains("source_sheet_index") && value["source_sheet_index"].is_number_unsigned()) descriptor.source_sheet_index = value["source_sheet_index"].get<size_t>();
    descriptor.source_range = value.value("source_range", std::string());
    descriptor.source_object = value.value("source_object", std::string());
    descriptor.import_processor_id = value.value("import_processor_id", std::string());
    descriptor.import_processor_version = value.value("import_processor_version", std::string());
    descriptor.origin.kind = value.value("origin_kind", std::string());
    descriptor.origin.source_representation_uri = value.value("origin_source_representation_uri", std::string());
    descriptor.origin.source_node_id = value.value("origin_source_node_id", std::string());
    descriptor.origin.table_index = value.value("origin_table_index", size_t(0));
    descriptor.origin.section_path = value.value("origin_section_path", std::vector<std::string>());
    descriptor.origin.caption = value.value("origin_caption", std::string());
    descriptor.origin.notes = value.value("origin_notes", std::vector<std::string>());
    const auto origin_header_mode = value.value("origin_header_mode", std::string("none"));
    if (origin_header_mode == "explicit") descriptor.origin.header_mode = common_agent_table_header_mode::explicit_;
    else if (origin_header_mode == "first_row") descriptor.origin.header_mode = common_agent_table_header_mode::first_row;
    else if (origin_header_mode == "first_column") descriptor.origin.header_mode = common_agent_table_header_mode::first_column;
    else if (origin_header_mode == "both") descriptor.origin.header_mode = common_agent_table_header_mode::both;
    else if (origin_header_mode == "ambiguous") descriptor.origin.header_mode = common_agent_table_header_mode::ambiguous;
    descriptor.origin.header_confidence = value.value("origin_header_confidence", 0.0);
    descriptor.origin.header_reason = value.value("origin_header_reason", std::string());
    descriptor.lineage.parent_dataset_uris = value.value("parent_dataset_uris", std::vector<std::string>());
    descriptor.lineage.operation = value.value("operation", std::string());
    descriptor.lineage.operation_summary = value.value("operation_summary", std::string());
    return validate_common_agent_dataset_descriptor(descriptor, common_agent_dataset_limits{}, error);
}

bool common_agent_cozo_data_store::list_dataset_descriptors(
        std::vector<common_agent_dataset_descriptor> & descriptors,
        std::string & error) {
    descriptors.clear();
    std::string raw;
    if (!run("?[dataset_uri] := *agent_dataset_metadata[dataset_uri, descriptor_json]", "{}", raw, error)) return false;
    const auto result = json::parse(raw, nullptr, false);
    if (!result.is_object() || !result.contains("rows")) {
        error = "dataset descriptor listing returned invalid data";
        return false;
    }
    std::vector<std::string> uris;
    for (const auto & row : result["rows"]) {
        if (row.is_array() && !row.empty() && row[0].is_string()) uris.push_back(row[0].get<std::string>());
    }
    std::sort(uris.begin(), uris.end());
    for (const auto & uri : uris) {
        common_agent_dataset_descriptor descriptor;
        if (!get_dataset_descriptor(uri, descriptor, error)) return false;
        descriptors.push_back(std::move(descriptor));
    }
    error.clear();
    return true;
}

bool common_agent_cozo_data_store::find_dataset_by_name(
        const std::string & name,
        common_agent_dataset_descriptor & descriptor,
        std::string & error) {
    descriptor = {};
    std::vector<common_agent_dataset_descriptor> descriptors;
    if (!list_dataset_descriptors(descriptors, error)) return false;
    std::string wanted;
    for (const char ch : name) if (!std::isspace(static_cast<unsigned char>(ch))) wanted += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (wanted.empty()) { error = "dataset name must not be empty"; return false; }
    const common_agent_dataset_descriptor * match = nullptr;
    for (const auto & candidate : descriptors) {
        std::string candidate_name;
        for (const char ch : candidate.ref.name) if (!std::isspace(static_cast<unsigned char>(ch))) candidate_name += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (candidate_name != wanted) continue;
        if (match != nullptr) {
            error = "dataset name is ambiguous; choose one of: " + match->ref.name + " (" + match->ref.uri + ")";
            for (const auto & option : descriptors) {
                if (normalized_dataset_name(option.ref.name) == wanted && option.ref.uri != match->ref.uri) {
                    error += ", " + option.ref.name + " (" + option.ref.uri + ")";
                }
            }
            return false;
        }
        match = &candidate;
    }
    if (match == nullptr) { error = "dataset name was not found"; return false; }
    descriptor = *match;
    error.clear();
    return true;
}

bool common_agent_cozo_data_store::execute(const std::string & operation, const std::string & request_json, std::string & result_json, std::string & error) {
    return execute_scoped(operation, request_json, {}, false, result_json, error);
}

bool common_agent_cozo_data_store::execute_scoped(const std::string & operation,
        const std::string & request_json, const common_agent_scope & scope,
        bool allow_network, std::string & result_json, std::string & error) {
    const auto request = json::parse(request_json, nullptr, false);
    if (!request.is_object()) { error = "data operation requires an object request"; return false; }
    const size_t max_scan_rows = std::min<size_t>(request.value("max_scan_rows", 10000), 100000);
    const size_t max_result_rows = std::min<size_t>(request.value("max_result_rows", 1000), 10000);
    if (max_scan_rows == 0 || max_result_rows == 0) { error = "max_scan_rows and max_result_rows must be greater than zero"; return false; }
    const bool is_join = operation == "data.join";
    if (is_join) {
        if (!request.contains("left") || !request["left"].is_string() || !request.contains("right") || !request["right"].is_string() || !request.contains("on") || !request["on"].is_array()) {
            error = "data.join requires left, right and on"; return false;
        }
    } else if (!request.contains("dataset") || !request["dataset"].is_string()) {
        error = operation + " requires dataset"; return false;
    }
    if (is_join) {
        for (const char * field : {"left", "right"}) {
            common_agent_dataset_descriptor descriptor;
            if (get_dataset_descriptor(request[field].get<std::string>(), descriptor, error) &&
                    descriptor.ref.storage_mode == common_agent_dataset_storage_mode::virtual_) {
                error = "joins over virtual datasets require an explicitly bounded complete materialization";
                return false;
            }
            error.clear();
        }
    } else {
        common_agent_dataset_descriptor descriptor;
        if (get_dataset_descriptor(request["dataset"].get<std::string>(), descriptor, error) &&
                descriptor.ref.storage_mode == common_agent_dataset_storage_mode::virtual_) {
            if (virtual_dataset_source_ == nullptr) {
                error = "virtual dataset source is unavailable in this host";
                return false;
            }
            if (!virtual_dataset_source_->execute(descriptor, operation, request_json,
                    scope, allow_network, result_json, error)) return false;
            if (request.value("materialize", false)) {
                const auto result = json::parse(result_json, nullptr, false);
                if (!result.is_object() || !result.value("complete", false) ||
                        result.value("scan_truncated", true) || result.value("result_truncated", true)) {
                    error = "cannot materialize an incomplete virtual dataset result";
                    return false;
                }
                if (!materialize_data_result(*this, operation, request, result_json, error)) return false;
            }
            return true;
        }
        error.clear();
    }
    const agent_cozo_query_runner run_query = [this](
            const std::string & script,
            const std::string & params_json,
            std::string & raw,
            std::string & query_error) {
        return run(script, params_json, raw, query_error);
    };
    const agent_cozo_scan_metadata_reader read_metadata = [&run_query](
            const std::string & dataset_name,
            size_t scan_limit,
            size_t & scanned,
            bool & truncated,
            std::string & metadata_error) {
        return agent_cozo_read_scan_metadata(dataset_name, scan_limit, scanned, truncated, run_query, metadata_error);
    };
    if (operation == "data.aggregate") {
        if (!agent_cozo_execute_native_aggregate(request, max_scan_rows, max_result_rows, run_query, read_metadata, result_json, error)) return false;
        return materialize_data_result(*this, operation, request, result_json, error);
    }
    if (operation == "data.join") {
        if (!agent_cozo_execute_native_join(request, max_scan_rows, max_result_rows, run_query, read_metadata, result_json, error)) return false;
        return materialize_data_result(*this, operation, request, result_json, error);
    }

    std::vector<json> rows;
    size_t scanned_rows = 0;
    bool scan_truncated = false;
    if (!is_join) {
        const auto conditions = operation == "data.filter" ? request.value("conditions", json::array()) : request.value("where", json::array());
        bool loaded = conditions.is_array() && !conditions.empty()
            ? agent_cozo_read_dataset_with_conditions(request["dataset"].get<std::string>(), conditions, max_scan_rows, rows, scanned_rows, scan_truncated, run_query, error)
            : agent_cozo_read_dataset(request["dataset"].get<std::string>(), max_scan_rows, rows, scanned_rows, scan_truncated, run_query, error);
        if (!loaded && error == "unsupported condition") {
            error.clear();
            loaded = agent_cozo_read_dataset(request["dataset"].get<std::string>(), max_scan_rows, rows, scanned_rows, scan_truncated, run_query, error);
        }
        if (!loaded) return false;
    }

    if (operation == "data.filter") {
        for (auto it = rows.begin(); it != rows.end();) {
            bool keep = true; for (const auto & condition : request.value("conditions", json::array())) if (!agent_cozo_match_condition(*it, condition)) keep = false;
            if (!keep) it = rows.erase(it); else ++it;
        }
        const auto limit = std::min<size_t>(request.value("limit", max_result_rows), max_result_rows);
        const bool result_truncated = rows.size() > limit;
        if (result_truncated) rows.resize(limit);
        result_json = json({{"rows", rows}, {"scanned_rows", scanned_rows}, {"row_count", rows.size()}, {"scan_truncated", scan_truncated}, {"result_truncated", result_truncated}}).dump();
        return materialize_data_result(*this, operation, request, result_json, error);
    } else if (operation == "data.query") {
        for (auto it = rows.begin(); it != rows.end();) {
            bool keep = true; for (const auto & condition : request.value("where", json::array())) if (!agent_cozo_match_condition(*it, condition)) keep = false;
            if (!keep) it = rows.erase(it); else ++it;
        }
        agent_cozo_sort_rows(rows, request.value("order_by", json::array()));
    } else if (operation == "statistics.describe") {
        const auto group_by = request.value("group_by", json::array());
        if (!group_by.is_array() || group_by.size() > 16) {
            error = "statistics.describe group_by must be an array with at most 16 fields";
            return false;
        }
        for (const auto & field : group_by) {
            if (!field.is_string() || field.get<std::string>().empty()) {
                error = "statistics.describe group_by fields must be non-empty strings";
                return false;
            }
        }
        common_agent_dataset_descriptor descriptor;
        const auto requested = request.value("columns", json::array());
        if (requested.is_array() && requested.empty() &&
                !get_dataset_descriptor(request["dataset"].get<std::string>(), descriptor, error)) return false;
        json requested_columns;
        if (!common_agent_resolve_numeric_columns(descriptor, requested, requested_columns, error)) return false;
        struct statistic_accumulator {
            size_t count = 0;
            size_t null_count = 0;
            double sum = 0;
            double sum_squares = 0;
            double minimum = 0;
            double maximum = 0;
        };
        struct group_accumulator {
            json values = json::object();
            std::map<std::string, statistic_accumulator> columns;
        };
        std::map<std::string, group_accumulator> groups;
        for (const auto & row : rows) {
            if (!row.is_object()) continue;
            json group_values = json::object();
            std::string group_key;
            for (const auto & field : group_by) {
                const auto name = field.get<std::string>();
                const auto value = row.contains(name) ? row[name] : json();
                group_values[name] = value;
                group_key += value.dump() + "\x1f";
            }
            auto & group = groups[group_key];
            group.values = std::move(group_values);
            for (const auto & name : requested_columns) {
                if (!name.is_string()) continue;
                const auto column = name.get<std::string>();
                auto & accumulator = group.columns[column];
                if (!row.contains(column) || row[column].is_null()) {
                    ++accumulator.null_count;
                    continue;
                }
                if (!row[column].is_number()) continue;
                const double value = row[column].get<double>();
                if (accumulator.count == 0) accumulator.minimum = accumulator.maximum = value;
                else {
                    accumulator.minimum = std::min(accumulator.minimum, value);
                    accumulator.maximum = std::max(accumulator.maximum, value);
                }
                accumulator.sum += value;
                accumulator.sum_squares += value * value;
                ++accumulator.count;
            }
        }
        if (group_by.empty() && groups.empty()) groups[""] = group_accumulator{};
        json columns = json::array();
        json grouped = json::array();
        for (auto & entry : groups) {
            json group = entry.second.values;
            json described = json::array();
            for (const auto & name : requested_columns) {
                if (!name.is_string()) continue;
                const auto column = name.get<std::string>();
                const auto & accumulator = entry.second.columns[column];
                const double variance = accumulator.count == 0 ? 0.0
                    : std::max(0.0, accumulator.sum_squares / accumulator.count -
                        (accumulator.sum / accumulator.count) * (accumulator.sum / accumulator.count));
                described.push_back({{"name", column}, {"count", accumulator.count},
                    {"null_count", accumulator.null_count},
                    {"min", accumulator.count ? json(accumulator.minimum) : json()},
                    {"max", accumulator.count ? json(accumulator.maximum) : json()},
                    {"mean", accumulator.count ? json(accumulator.sum / accumulator.count) : json()},
                    {"stddev", accumulator.count ? json(std::sqrt(variance)) : json()}});
            }
            if (group_by.empty()) columns = std::move(described);
            else {
                group["columns"] = std::move(described);
                grouped.push_back(std::move(group));
            }
        }
        result_json = json({{"dataset", request["dataset"]}, {"selected_columns", requested_columns},
            {"columns", columns}, {"groups", grouped},
            {"group_by", group_by}, {"scanned_rows", scanned_rows},
            {"scan_truncated", scan_truncated}}).dump(); return true;
    } else if (operation == "statistics.outliers") {
        const auto method = request.value("method", std::string("iqr"));
        if (method != "iqr") { error = "statistics.outliers only supports the iqr method"; return false; }
        const double multiplier = request.value("multiplier", 1.5);
        if (!(multiplier >= 0.1 && multiplier <= 10.0)) {
            error = "statistics.outliers multiplier must be between 0.1 and 10.0";
            return false;
        }
        const auto group_by = request.value("group_by", json::array());
        if (!group_by.is_array() || group_by.size() > 16) {
            error = "statistics.outliers group_by must be an array with at most 16 fields";
            return false;
        }
        for (const auto & field : group_by) {
            if (!field.is_string() || field.get<std::string>().empty()) {
                error = "statistics.outliers group_by fields must be non-empty strings";
                return false;
            }
        }
        json requested_columns = request.value("columns", json::array());
        if (requested_columns.empty() && request.contains("column")) {
            requested_columns = json::array({request["column"]});
        }
        if (requested_columns.empty()) {
            common_agent_dataset_descriptor descriptor;
            if (!get_dataset_descriptor(request["dataset"].get<std::string>(), descriptor, error)) return false;
            for (const auto & column : descriptor.columns) {
                if (column.type == common_agent_dataset_column_type::integer ||
                        column.type == common_agent_dataset_column_type::decimal) {
                    requested_columns.push_back(column.name);
                    if (requested_columns.size() >= 32) break;
                }
            }
        }
        for (const auto & column : requested_columns) {
            if (!column.is_string() || column.get<std::string>().empty()) {
                error = "statistics.outliers columns must contain non-empty strings";
                return false;
            }
        }
        struct outlier_group {
            json values = json::object();
            std::map<std::string, std::vector<std::pair<double, json>>> observations;
        };
        std::map<std::string, outlier_group> groups;
        for (const auto & row : rows) {
            if (!row.is_object()) continue;
            json group_values = json::object();
            std::string group_key;
            for (const auto & field : group_by) {
                const auto name = field.get<std::string>();
                const auto value = row.contains(name) ? row[name] : json();
                group_values[name] = value;
                group_key += value.dump() + "\x1f";
            }
            auto & group = groups[group_key];
            group.values = std::move(group_values);
            for (const auto & column : requested_columns) {
                const auto name = column.get<std::string>();
                if (row.contains(name) && row[name].is_number()) {
                    group.observations[name].push_back({row[name].get<double>(), row});
                }
            }
        }
        const auto quantile = [](std::vector<double> values, double probability) {
            std::sort(values.begin(), values.end());
            if (values.empty()) return 0.0;
            const double position = probability * static_cast<double>(values.size() - 1);
            const size_t lower = static_cast<size_t>(position);
            const size_t upper = std::min(values.size() - 1, lower + 1);
            return values[lower] + (values[upper] - values[lower]) * (position - static_cast<double>(lower));
        };
        json output_columns = json::array();
        for (const auto & column : requested_columns) {
            const auto name = column.get<std::string>();
            json output_groups = json::array();
            for (const auto & entry : groups) {
                const auto found = entry.second.observations.find(name);
                if (found == entry.second.observations.end()) continue;
                const auto & observations = found->second;
                json output_group = entry.second.values;
                output_group["count"] = observations.size();
                output_group["outliers"] = json::array();
                if (observations.size() >= 4) {
                    std::vector<double> values;
                    values.reserve(observations.size());
                    for (const auto & observation : observations) values.push_back(observation.first);
                    const double q1 = quantile(values, 0.25);
                    const double q3 = quantile(values, 0.75);
                    const double iqr = q3 - q1;
                    const double lower = q1 - multiplier * iqr;
                    const double upper = q3 + multiplier * iqr;
                    output_group["q1"] = q1;
                    output_group["q3"] = q3;
                    output_group["iqr"] = iqr;
                    output_group["lower"] = lower;
                    output_group["upper"] = upper;
                    for (const auto & observation : observations) {
                        if (observation.first < lower || observation.first > upper) {
                            output_group["outliers"].push_back({{"value", observation.first}, {"row", observation.second}});
                        }
                    }
                }
                output_groups.push_back(std::move(output_group));
            }
            output_columns.push_back({{"name", name}, {"groups", output_groups}});
        }
        result_json = json({{"method", method}, {"multiplier", multiplier},
            {"group_by", group_by}, {"columns", output_columns},
            {"scanned_rows", scanned_rows}, {"scan_truncated", scan_truncated}}).dump();
        return true;
    } else if (operation == "statistics.value_counts") {
        if (!request.contains("column") || !request["column"].is_string() || request["column"].get<std::string>().empty()) {
            error = "statistics.value_counts requires a non-empty column";
            return false;
        }
        const auto column = request["column"].get<std::string>();
        const size_t limit = std::min<size_t>(request.value("limit", max_result_rows), 1000);
        if (limit == 0) { error = "statistics.value_counts limit must be greater than zero"; return false; }
        struct value_count { json value; size_t count = 0; };
        std::map<std::string, value_count> counts;
        size_t null_count = 0;
        for (const auto & row : rows) {
            if (!row.is_object() || !row.contains(column) || row[column].is_null()) { ++null_count; continue; }
            const auto key = row[column].dump();
            auto & entry = counts[key];
            entry.value = row[column];
            ++entry.count;
        }
        std::vector<value_count> ordered;
        ordered.reserve(counts.size());
        for (auto & entry : counts) ordered.push_back(std::move(entry.second));
        std::sort(ordered.begin(), ordered.end(), [](const value_count & left, const value_count & right) {
            if (left.count != right.count) return left.count > right.count;
            return left.value.dump() < right.value.dump();
        });
        const bool result_truncated = ordered.size() > limit;
        if (result_truncated) ordered.resize(limit);
        json values = json::array();
        for (const auto & entry : ordered) values.push_back({{"value", entry.value}, {"count", entry.count}});
        result_json = json({{"column", column}, {"values", values}, {"distinct_count", counts.size()},
            {"null_count", null_count}, {"scanned_rows", scanned_rows}, {"scan_truncated", scan_truncated},
            {"result_truncated", result_truncated}}).dump();
        return true;
    } else if (operation == "data.transform") {
        for (auto & row : rows) for (const auto & transform : request.value("operations", json::array())) if (transform.is_object()) {
            const auto type = transform.value("type", std::string());
            if (type == "rename" && transform.contains("from") && transform.contains("to")) { const auto from = transform["from"].get<std::string>(), to = transform["to"].get<std::string>(); if (row.contains(from)) { row[to] = row[from]; row.erase(from); } }
            else if (type == "drop" && transform.contains("column")) row.erase(transform["column"].get<std::string>());
        }
        const bool result_truncated = rows.size() > max_result_rows;
        if (result_truncated) rows.resize(max_result_rows);
        result_json = json({{"rows", rows}, {"scanned_rows", scanned_rows}, {"row_count", rows.size()}, {"scan_truncated", scan_truncated}, {"result_truncated", result_truncated}}).dump(); return materialize_data_result(*this, operation, request, result_json, error);
    }

    const auto selected = request.value("select", json::array());
    const size_t limit = std::min<size_t>(request.value("limit", max_result_rows), max_result_rows);
    json columns = json::array(), output_rows = json::array();
    if (!selected.empty()) columns = selected;
    else if (!rows.empty()) for (auto it = rows[0].begin(); it != rows[0].end(); ++it) columns.push_back(it.key());
    const size_t offset = std::min<size_t>(request.value("offset", 0), rows.size());
    std::set<std::string> distinct_rows;
    for (size_t index = offset; index < rows.size() && output_rows.size() < limit; ++index) {
        const auto & row = rows[index];
        json projected;
        if (selected.empty()) projected = row;
        else { projected = json::array(); for (const auto & column : selected) projected.push_back(row.value(column.get<std::string>(), json())); }
        if (request.value("distinct", false) && !distinct_rows.insert(projected.dump()).second) continue;
        output_rows.push_back(std::move(projected));
    }
        result_json = json({{"columns", columns}, {"rows", output_rows}, {"scanned_rows", scanned_rows}, {"row_count", output_rows.size()}, {"scan_truncated", scan_truncated}, {"result_truncated", rows.size() > output_rows.size()}}).dump();
    return materialize_data_result(*this, operation, request, result_json, error);
}
