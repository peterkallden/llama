#include "agent/dataset/dataset-json.h"
#include "json-schema-validator.h"
#include "agent/tooling/contracts/tool-result-schema.h"

#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s (%s)\n", __LINE__, #expr, error.c_str()); return 1; } } while (false)

int main() {
    using json = nlohmann::ordered_json;
    std::string error, normalized;
    common_agent_dataset_descriptor source;
    source.ref.uri = "dataset://local/sales";
    source.ref.name = "Sales";
    source.ref.row_count = 2;
    source.ref.column_count = 2;
    source.ref.source_resource_uri = "resource://input/sales";
    source.ref.source_representation = "csv:dataset";
    source.ref.source_provider = "private-provider";
    source.ref.source_operation = "fetch";
    source.ref.source_request_json = R"({"limit":2})";
    source.ref.retrieved_at = 123;
    source.ref.content_hash = "sha256:test";
    source.columns = {{"region", common_agent_dataset_column_type::string, false},
                      {"amount", common_agent_dataset_column_type::decimal, true}};
    source.capabilities = {"query", "aggregate"};
    source.read_context_id = "host-only-cursor";
    source.source_workbook_name = "workbook";
    source.source_sheet_name = "Sales";
    source.source_sheet_index = 0;
    source.source_range = "A1:B3";
    source.source_object = "table";
    source.import_processor_id = "import-v1";
    source.import_processor_version = "1";
    source.origin.kind = "csv_resource";
    source.origin.source_representation_uri = "resource://input/table";
    source.origin.source_node_id = "node-1";
    source.origin.table_index = 1;
    source.origin.section_path = {"Revenue"};
    source.origin.caption = "Sales";
    source.origin.notes = {"controlled"};
    source.origin.header_mode = common_agent_table_header_mode::first_row;
    source.origin.header_confidence = 0.9;
    source.origin.header_reason = "declared";
    source.lineage.parent_dataset_uris = {"dataset://local/parent"};
    source.lineage.operation = "import";
    source.lineage.operation_summary = "Imported table";
    const auto full = common_agent_dataset_descriptor_to_json(source);
    common_agent_dataset_descriptor restored;
    CHECK(common_agent_dataset_descriptor_from_json(full, restored, error));
    CHECK(common_agent_dataset_descriptor_to_json(restored) == full);
    CHECK(restored.source_sheet_index && *restored.source_sheet_index == 0);
    CHECK(restored.read_context_id == source.read_context_id && restored.capabilities == source.capabilities);
    CHECK(common_schema_normalize_and_validate_object(full.dump(), common_agent_dataset_descriptor_json_schema().dump(), normalized, error));
    const auto compact = common_agent_dataset_ref_to_json(source.ref);
    CHECK(!compact.contains("source_provider") && !compact.contains("source_request_json") && !compact.contains("read_context_id"));
    const auto compact_schema = common_agent_dataset_ref_json_schema();
    CHECK(!compact_schema["properties"].contains("source_provider") && !compact_schema["properties"].contains("read_context_id"));
    CHECK(common_schema_normalize_and_validate_object(compact.dump(), compact_schema.dump(), normalized, error));
    const auto envelope = common_tool_success_payload_schema(R"({"type":"object"})");
    CHECK(envelope["properties"]["dataset_refs"]["items"] == compact_schema);
    CHECK(common_schema_normalize_and_validate_object(json{{"ok",true},{"result",json::object()},{"dataset_refs",json::array({compact})}}.dump(), envelope.dump(), normalized, error));

    auto legacy = full;
    for (const char * name : {"capabilities", "read_context_id", "storage_mode", "count_kind", "source_sheet_index"}) legacy.erase(name);
    CHECK(common_agent_dataset_descriptor_from_json(legacy, restored, error));
    CHECK(restored.capabilities.empty() && restored.read_context_id.empty() && !restored.source_sheet_index);
    CHECK(restored.ref.storage_mode == common_agent_dataset_storage_mode::materialized && restored.ref.count_kind == common_agent_dataset_count_kind::exact);
    auto with_null_index = full;
    with_null_index["source_sheet_index"] = nullptr;
    CHECK(common_agent_dataset_descriptor_from_json(with_null_index, restored, error) && !restored.source_sheet_index);

    // Unknown historical column/header labels retain the existing fallback policy.
    legacy["columns"][0]["type"] = "future-type";
    legacy["origin_header_mode"] = "future-header";
    CHECK(common_agent_dataset_descriptor_from_json(legacy, restored, error));
    CHECK(restored.columns[0].type == common_agent_dataset_column_type::unknown && restored.origin.header_mode == common_agent_table_header_mode::none);
    const auto unchanged = common_agent_dataset_descriptor_to_json(restored);
    for (const auto & key : {"storage_mode", "count_kind", "columns", "source_sheet_index", "row_count"}) {
        auto invalid = full;
        if (std::string(key) == "row_count") invalid[key] = -1;
        else invalid[key] = "invalid";
        CHECK(!common_agent_dataset_descriptor_from_json(invalid, restored, error));
        CHECK(error.find(key) != std::string::npos && common_agent_dataset_descriptor_to_json(restored) == unchanged);
    }
    auto invalid_ref = compact;
    invalid_ref["count_kind"] = "invalid";
    common_agent_dataset_ref ref = source.ref;
    CHECK(!common_agent_dataset_ref_from_json(invalid_ref, ref, error) && ref.uri == source.ref.uri);
    return 0;
}
