#include "agent/tooling/contracts/resource-tool-contract.h"
#include "agent/tooling/contracts/web-tool-contract.h"
#include "json-schema-validator.h"
#include "agent/tooling/catalog/tool-catalog.h"
#include "agent/tooling/bridge/tool-chat-bridge.h"
#include "resource/resource-json.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

#define CHECK(...) do { if (!(__VA_ARGS__)) { std::fprintf(stderr, "%d: %s (%s)\n", __LINE__, #__VA_ARGS__, error.c_str()); return 1; } } while (false)

int main() {
    using json = nlohmann::ordered_json;
    std::string error, normalized;
    agent_resource_descriptor resource;
    resource.uri = "resource://session/example";
    resource.name = "example.txt";
    resource.description = "Example";
    resource.mime_type = "text/plain";
    resource.size_bytes = 12;
    resource.sha256 = "digest";
    resource.scope = common_runtime_resource_scope::session;
    resource.namespace_id = "private-namespace";
    resource.session_id = "private-session";
    resource.tool_call_id = "private-call";
    resource.metadata.source_provider = "private-provider";
    resource.metadata.source_request_json = R"({"private":true})";
    const auto value = common_tool_resource_descriptor_to_json(resource);
    // Frozen public wire shape: storage identity and provenance are not added.
    const auto expected = json::parse(R"({"uri":"resource://session/example","name":"example.txt","description":"Example","mime_type":"text/plain","size_bytes":12,"sha256":"digest","scope":"session","metadata":{"purpose":"","content_summary":"","usage_hint":"","limitations":"","keywords":[],"entities":[],"processing_cache_key":"","declared_language":"","resolved_language":"","language_confidence":0.0,"language_source":""}})");
    CHECK(value == expected);
    CHECK(common_schema_normalize_and_validate_object(value.dump(), common_resource_public_json::descriptor_schema().dump(), normalized, error));
    resource.lineage = {"resource://parent", 0, 2, 0, 12, 0, "host.chunk.text.v1"};
    const auto child = common_tool_resource_descriptor_to_json(resource);
    CHECK(child["lineage"]["chunk_index"] == 0 && child["lineage"]["byte_offset"] == 0);
    CHECK(child["lineage"]["parent_uri"] == "resource://parent" && !child.contains("namespace_id"));
    CHECK(!child["metadata"].contains("source_provider") && !child["metadata"].contains("source_request_json"));
    CHECK(common_schema_normalize_and_validate_object(child.dump(), common_resource_public_json::descriptor_schema().dump(), normalized, error));

    auto read = common_tool_resource_read_result_to_json({resource,"text","hello",{}});
    CHECK(!read.contains("content_encoding") && !read.contains("range"));
    CHECK(common_tool_resource_read_result_to_json({resource,"bytes","AA==","base64"})["content_encoding"] == "base64");
    common_tool_resource_read_range range{0,5,12,7,true,false,true,5};
    read["range"] = common_tool_resource_read_range_to_json(range);
    CHECK(read["range"] == json::parse(R"({"offset":0,"bytes_read":5,"requested_bytes":12,"remaining_bytes":7,"has_more":true,"resource_complete":false,"resource_has_more":true,"next_offset":5})"));
    CHECK(common_schema_normalize_and_validate_object(read.dump(), common_tool_resource_read_result_json_schema().dump(), normalized, error));
    range = {5,7,7,0,false,true,false,std::nullopt};
    const auto last_page = common_tool_resource_read_range_to_json(range);
    CHECK(!last_page.contains("next_offset") && last_page["remaining_bytes"] == 0 && last_page["has_more"] == false);
    const auto inspection = common_tool_resource_inspect_result_to_json({resource,{"text","bytes"}});
    CHECK(inspection["content_included"] == false && !inspection.contains("content"));
    CHECK(common_schema_normalize_and_validate_object(inspection.dump(), common_tool_resource_inspect_result_json_schema().dump(), normalized, error));
    auto invalid_inspection = inspection;
    invalid_inspection["resource"] = resource.uri;
    CHECK(!common_schema_normalize_and_validate_object(invalid_inspection.dump(), common_tool_resource_inspect_result_json_schema().dump(), normalized, error));
    auto invalid_page = read;
    invalid_page["range"]["bytes_read"] = "five";
    CHECK(!common_schema_normalize_and_validate_object(invalid_page.dump(), common_tool_resource_read_result_json_schema().dump(), normalized, error));

    common_tool_web_fetch_result fetched{"https://example.test","https://example.test/final",200,"text/plain","Title",std::string(1023,'x') + "\xc3\xa5" + "tail",false};
    const auto preview = common_tool_web_fetch_make_inline_result(fetched);
    auto preview_json = common_tool_web_fetch_inline_result_to_json(preview);
    CHECK(preview.text_excerpt.size() == 1023 && preview.preview_truncated && !preview.truncated);
    CHECK(preview.text_length == fetched.text.size() && !preview_json.contains("resource_ref") && !preview_json.contains("text"));
    CHECK(common_tool_web_fetch_result_to_json(fetched)["text"] == fetched.text);
    std::ifstream legacy_schema(std::filesystem::path(__FILE__).parent_path() / "snapshots/tool-web-fetch-result.schema");
    CHECK(legacy_schema.good());
    CHECK(json::parse(legacy_schema) == common_tool_web_fetch_inline_result_json_schema());
    const auto retained = common_tool_web_fetch_make_inline_result(fetched,resource.uri);
    CHECK(common_tool_web_fetch_inline_result_to_json(retained)["resource_ref"] == resource.uri);
    CHECK(common_schema_normalize_and_validate_object(preview_json.dump(), common_tool_web_fetch_inline_result_json_schema().dump(), normalized, error));
    preview_json["text_excerpt"] = std::string(1025,'x');
    CHECK(!common_schema_normalize_and_validate_object(preview_json.dump(), common_tool_web_fetch_inline_result_json_schema().dump(), normalized, error));

    common_tool_catalog catalog;
    common_tool_bootstrap_result boot;
    CHECK(catalog.bootstrap("memory",boot,error));
    CHECK(json::parse(catalog.find_definition("resource.read")->result_schema_json) == common_tool_resource_read_result_json_schema());
    CHECK(json::parse(catalog.find_definition("resource.inspect")->result_schema_json) == common_tool_resource_inspect_result_json_schema());
    CHECK(json::parse(catalog.find_definition("resource.read")->model_result_schema_json) == json{{"type","object"}});
    CHECK(json::parse(catalog.find_definition("resource.inspect")->model_result_schema_json) == json{{"type","object"}});
    for (const char * name : {"resource.read", "resource.inspect"}) {
        common_chat_tool projected;
        CHECK(common_tool_definition_to_chat_tool(*catalog.find_definition(name),projected,error));
        CHECK(projected.description.find("Returns: result.") != std::string::npos);
    }
    CHECK(json::parse(catalog.find_definition("web.fetch")->result_schema_json) == common_tool_web_fetch_inline_result_json_schema());
    CHECK(json::parse(catalog.find_definition("web.fetch")->model_result_schema_json) == common_tool_web_fetch_inline_result_json_schema());
    return 0;
}
