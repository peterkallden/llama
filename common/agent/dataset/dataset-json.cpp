#include "agent/dataset/dataset-json.h"
#include "json-field-mapping.h"

namespace common_json_fields {
template <> struct enum_contract<common_agent_dataset_storage_mode> {
    static constexpr int last = static_cast<int>(common_agent_dataset_storage_mode::virtual_);
    static const char * name(common_agent_dataset_storage_mode value) { return common_agent_dataset_storage_mode_name(value); }
    static bool unknown(common_agent_dataset_storage_mode &) { return false; }
};
template <> struct enum_contract<common_agent_dataset_count_kind> {
    static constexpr int last = static_cast<int>(common_agent_dataset_count_kind::unknown);
    static const char * name(common_agent_dataset_count_kind value) { return common_agent_dataset_count_kind_name(value); }
    static bool unknown(common_agent_dataset_count_kind &) { return false; }
};
template <> struct enum_contract<common_agent_dataset_column_type> {
    static constexpr int last = static_cast<int>(common_agent_dataset_column_type::unknown);
    static const char * name(common_agent_dataset_column_type value) { return common_agent_dataset_column_type_name(value); }
    static bool unknown(common_agent_dataset_column_type & value) { value = common_agent_dataset_column_type::unknown; return true; }
};
template <> struct enum_contract<common_agent_table_header_mode> {
    static constexpr int last = static_cast<int>(common_agent_table_header_mode::ambiguous);
    static const char * name(common_agent_table_header_mode value) { return common_agent_table_header_mode_name(value); }
    static bool unknown(common_agent_table_header_mode & value) { value = common_agent_table_header_mode::none; return true; }
};

} // namespace common_json_fields

namespace {
using namespace common_json_fields;

template <typename Record, typename Visitor>
void reference_fields(Record & record, common_agent_dataset_ref_json_projection projection, Visitor && visit) {
    visit("uri", record.uri);
    visit("name", record.name);
    visit("row_count", record.row_count);
    visit("column_count", record.column_count);
    visit("source_resource_uri", record.source_resource_uri);
    visit("source_representation", record.source_representation);
    visit("storage_mode", record.storage_mode);
    visit("count_kind", record.count_kind);
    if (projection == common_agent_dataset_ref_json_projection::full) {
        visit("source_provider", record.source_provider);
        visit("source_operation", record.source_operation);
        visit("source_request_json", record.source_request_json);
        visit("retrieved_at", record.retrieved_at);
        visit("content_hash", record.content_hash);
    }
}

template <typename Record, typename Visitor>
void column_fields(Record & record, Visitor && visit) {
    visit("name", record.name);
    visit("type", record.type);
    visit("nullable", record.nullable);
}

template <typename Record, typename Visitor>
void descriptor_fields(Record & record, Visitor && visit) {
    reference_fields(record.ref, common_agent_dataset_ref_json_projection::full, visit);
    visit("capabilities", record.capabilities);
    visit("read_context_id", record.read_context_id);
    visit("columns", record.columns);
    visit("source_workbook_name", record.source_workbook_name);
    visit("source_sheet_name", record.source_sheet_name);
    visit("source_sheet_index", record.source_sheet_index);
    visit("source_range", record.source_range);
    visit("source_object", record.source_object);
    visit("import_processor_id", record.import_processor_id);
    visit("import_processor_version", record.import_processor_version);
    visit("origin_kind", record.origin.kind);
    visit("origin_source_representation_uri", record.origin.source_representation_uri);
    visit("origin_source_node_id", record.origin.source_node_id);
    visit("origin_table_index", record.origin.table_index);
    visit("origin_section_path", record.origin.section_path);
    visit("origin_caption", record.origin.caption);
    visit("origin_notes", record.origin.notes);
    visit("origin_header_mode", record.origin.header_mode);
    visit("origin_header_confidence", record.origin.header_confidence);
    visit("origin_header_reason", record.origin.header_reason);
    visit("parent_dataset_uris", record.lineage.parent_dataset_uris);
    visit("operation", record.lineage.operation);
    visit("operation_summary", record.lineage.operation_summary);
}

} // namespace

namespace common_json_fields {
template <> struct field_codec<common_agent_dataset_column> {
    static json encode(const common_agent_dataset_column & value) { json_writer writer; column_fields(value, writer); return writer.value; }
    static void decode(const json & value, common_agent_dataset_column & result) {
        if (!value.is_object()) throw std::runtime_error("dataset column must be an object");
        column_fields(result, json_reader{value});
    }
    static json schema() { schema_writer writer; common_agent_dataset_column column; column_fields(column, writer); return writer.value; }
};
} // namespace common_json_fields

nlohmann::ordered_json common_agent_dataset_ref_to_json(
        const common_agent_dataset_ref & ref, common_agent_dataset_ref_json_projection projection) {
    json_writer writer;
    reference_fields(ref, projection, writer);
    return writer.value;
}

bool common_agent_dataset_ref_from_json(const nlohmann::ordered_json & value,
        common_agent_dataset_ref & ref, std::string & error) {
    error.clear();
    if (!value.is_object()) { error = "dataset ref JSON must be an object"; return false; }
    try {
        common_agent_dataset_ref decoded;
        reference_fields(decoded, common_agent_dataset_ref_json_projection::full, json_reader{value});
        if (!validate_common_agent_dataset_ref(decoded, error)) return false;
        ref = std::move(decoded);
        return true;
    } catch (const std::exception & exception) { error = "invalid dataset ref: " + std::string(exception.what()); return false; }
}

nlohmann::ordered_json common_agent_dataset_descriptor_to_json(const common_agent_dataset_descriptor & descriptor) {
    json_writer writer;
    descriptor_fields(descriptor, writer);
    return writer.value;
}

bool common_agent_dataset_descriptor_from_json(const nlohmann::ordered_json & value,
        common_agent_dataset_descriptor & descriptor, std::string & error) {
    error.clear();
    if (!value.is_object()) { error = "dataset descriptor JSON must be an object"; return false; }
    try {
        common_agent_dataset_descriptor decoded;
        descriptor_fields(decoded, json_reader{value});
        if (!validate_common_agent_dataset_descriptor(decoded, common_agent_dataset_limits{}, error)) return false;
        descriptor = std::move(decoded);
        return true;
    } catch (const std::exception & exception) { error = "invalid dataset descriptor: " + std::string(exception.what()); return false; }
}

nlohmann::ordered_json common_agent_dataset_ref_json_schema(common_agent_dataset_ref_json_projection projection) {
    schema_writer writer;
    common_agent_dataset_ref ref;
    reference_fields(ref, projection, writer);
    writer.value["properties"]["uri"]["x-agent-type"] = "dataset_ref";
    return writer.value;
}

nlohmann::ordered_json common_agent_dataset_descriptor_json_schema() {
    schema_writer writer;
    common_agent_dataset_descriptor descriptor;
    descriptor_fields(descriptor, writer);
    return writer.value;
}
