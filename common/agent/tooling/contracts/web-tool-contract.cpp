#include "agent/tooling/contracts/web-tool-contract.h"
#include "json-field-mapping.h"
#include <algorithm>
#include <utility>

namespace {
using namespace common_json_fields;
template <typename Record, typename Visitor>
void http_fields(const Record & record, Visitor & visit) {
    visit("url", record.url);
    visit("final_url", record.final_url);
    visit("status", record.status);
    visit("content_type", record.content_type);
    visit("title", record.title);
}
template <typename Visitor>
void fetched_fields(const common_tool_web_fetch_result & record, Visitor & visit) {
    http_fields(record, visit);
    visit("text", record.text);
    visit("truncated", record.truncated);
}
template <typename Visitor>
void preview_fields(const common_tool_web_fetch_inline_result & record, Visitor & visit, bool include_absent = false) {
    http_fields(record, visit);
    visit("text_excerpt", record.text_excerpt, {{"maxLength",common_tool_web_preview_max_bytes}});
    visit("text_length", record.text_length, {{"description","UTF-8 byte length of extracted text."}});
    visit("truncated", record.truncated, {{"description","The fetched body was truncated by max_bytes."}});
    visit("preview_truncated", record.preview_truncated, {{"description","The inline text_excerpt is shorter than the available extracted text."}});
    if (include_absent || !record.resource_ref.empty()) visit("resource_ref", record.resource_ref, {{"x-agent-type","resource_ref"}});
}
} // namespace

nlohmann::ordered_json common_tool_web_fetch_result_to_json(const common_tool_web_fetch_result & result) {
    common_json_fields::json_writer writer;
    fetched_fields(result, writer);
    return writer.value;
}
nlohmann::ordered_json common_tool_web_fetch_inline_result_to_json(const common_tool_web_fetch_inline_result & result) {
    common_json_fields::json_writer writer;
    preview_fields(result, writer);
    return writer.value;
}
nlohmann::ordered_json common_tool_web_fetch_inline_result_json_schema() {
    common_json_fields::schema_writer writer;
    preview_fields(common_tool_web_fetch_inline_result{}, writer, true);
    // Preserve the established model schema: byte length has no advertised bound.
    writer.value["properties"]["text_length"].erase("minimum");
    return writer.value;
}

common_tool_web_fetch_inline_result common_tool_web_fetch_make_inline_result(
        const common_tool_web_fetch_result & result,
        std::string resource_ref,
        size_t max_preview_bytes) {
    size_t preview_bytes = std::min(max_preview_bytes, result.text.size());
    if (preview_bytes < result.text.size()) {
        // Do not return a partial UTF-8 code point in a JSON string.
        while (preview_bytes > 0 &&
                (static_cast<unsigned char>(result.text[preview_bytes]) & 0xc0) == 0x80) {
            --preview_bytes;
        }
    }
    return {
        result.url,
        result.final_url,
        result.status,
        result.content_type,
        result.title,
        result.text.substr(0, preview_bytes),
        result.text.size(),
        result.truncated,
        std::move(resource_ref),
        preview_bytes < result.text.size(),
    };
}


nlohmann::ordered_json common_tool_web_search_result_to_json(
        const common_tool_web_search_result & result) {
    nlohmann::ordered_json payload = {
        {"results", result.results},
        {"provider", result.provider},
    };
    if (result.truncated.has_value()) {
        payload["truncated"] = *result.truncated;
    }
    if (result.total_results.has_value()) {
        payload["total_results"] = *result.total_results;
    }
    return payload;
}
