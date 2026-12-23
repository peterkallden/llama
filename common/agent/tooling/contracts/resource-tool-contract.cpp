#include "agent/tooling/contracts/resource-tool-contract.h"
#include "resource/resource-json.h"

namespace {
using namespace common_json_fields;
template <typename Visitor>
void range_fields(const common_tool_resource_read_range & record, Visitor & visit, bool include_absent = false) {
    visit("offset", record.offset);
    visit("bytes_read", record.bytes_read);
    visit("requested_bytes", record.requested_bytes);
    visit("remaining_bytes", record.remaining_bytes);
    visit("has_more", record.has_more);
    visit("resource_complete", record.resource_complete);
    visit("resource_has_more", record.resource_has_more);
    if (include_absent || record.next_offset) visit("next_offset", record.next_offset.value_or(0));
}
template <typename Visitor>
void read_fields(const common_tool_resource_read_result & record, Visitor & visit, bool describe = false) {
    visit.object("resource", record.resource, [describe](const auto & value, auto & nested) {
        common_resource_public_json::descriptor_fields(value, nested, describe);
    });
    visit("representation", record.representation);
    visit("content", record.content);
    if (describe || !record.content_encoding.empty()) visit("content_encoding", record.content_encoding);
    if (describe) visit.object("range", common_tool_resource_read_range{}, [](const auto & value, auto & nested) { range_fields(value, nested, true); });
}
template <typename Visitor>
void inspect_fields(const common_tool_resource_inspect_result & record, Visitor & visit, bool describe = false) {
    visit.object("resource", record.resource, [describe](const auto & value, auto & nested) {
        common_resource_public_json::descriptor_fields(value, nested, describe);
    });
    visit("available_representations", record.available_representations);
    const bool included = false;
    const std::string access = "Metadata only. Use resource.read on this resource to inspect its content; repeating resource.inspect does not read bytes.";
    visit("content_included", included);
    visit("content_access", access);
}
} // namespace

nlohmann::ordered_json common_tool_resource_descriptor_to_json(const agent_resource_descriptor & descriptor) {
    return common_resource_public_json::descriptor_to_json(descriptor);
}
nlohmann::ordered_json common_tool_resource_read_result_to_json(const common_tool_resource_read_result & result) {
    common_json_fields::json_writer writer;
    read_fields(result, writer);
    return writer.value;
}
nlohmann::ordered_json common_tool_resource_inspect_result_to_json(const common_tool_resource_inspect_result & result) {
    common_json_fields::json_writer writer;
    inspect_fields(result, writer);
    return writer.value;
}
nlohmann::ordered_json common_tool_resource_read_range_to_json(const common_tool_resource_read_range & range) {
    common_json_fields::json_writer writer;
    range_fields(range, writer);
    return writer.value;
}
nlohmann::ordered_json common_tool_resource_read_result_json_schema() {
    common_json_fields::schema_writer writer;
    read_fields(common_tool_resource_read_result{}, writer, true);
    return writer.value;
}
nlohmann::ordered_json common_tool_resource_inspect_result_json_schema() {
    common_json_fields::schema_writer writer;
    inspect_fields(common_tool_resource_inspect_result{}, writer, true);
    return writer.value;
}
