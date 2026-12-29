#pragma once
#include <string>
#include <cstddef>
#include <utility>
#include <set>

// A model-facing view of an executed result. Execution and proof payloads stay
// unchanged. Only canonical conjunctive equality predicates supply row context.
template <typename Json>
Json common_result_context(const Json & result, const Json & arguments) {
    if (!result.is_object()) return result;
    Json metadata = Json::object();
    Json records = Json::array();
    const bool has_rows = result.contains("rows") && result["rows"].is_array();
    const bool has_columns = result.contains("columns") && result["columns"].is_array();
    bool named_rows = has_rows;
    if (has_rows) for (const auto & row : result["rows"]) {
        if (!row.is_object()) { named_rows = false; break; }
    }
    const bool tabular = has_rows && (has_columns || named_rows);
    if (!tabular) {
        if (result.contains("rows") && result["rows"].is_number()) metadata["rows"] = result["rows"];
        if (result.contains("columns") && result["columns"].is_number()) metadata["columns"] = result["columns"];
        if (metadata.empty()) return result;
        auto view = result;
        view.erase("rows"); view.erase("columns"); view["metadata"] = metadata;
        return view;
    }
    Json context = Json::object();
    if (arguments.is_object() && arguments.contains("where") && arguments["where"].is_array()) {
        bool valid = true;
        for (const auto & predicate : arguments["where"]) {
            if (!predicate.is_object() || !predicate.contains("field") || !predicate["field"].is_string() ||
                    !predicate.contains("operator") || predicate["operator"] != "=" ||
                    !predicate.contains("value") || predicate["value"].is_structured()) { valid = false; break; }
            const auto field = predicate["field"].template get<std::string>();
            if (context.contains(field) && context[field] != predicate["value"]) { valid = false; break; }
            context[field] = predicate["value"];
        }
        if (!valid) context = Json::object();
    }
    for (const auto & row : result["rows"]) {
        Json record = row.is_object() ? row : Json::object();
        if (row.is_array()) for (size_t i = 0; i < row.size() && i < result["columns"].size(); ++i)
            if (result["columns"][i].is_string()) record[result["columns"][i].template get<std::string>()] = row[i];
        if (!row.is_array() && !row.is_object()) return result;
        for (const auto & field : context.items()) if (!record.contains(field.key())) record[field.key()] = field.value();
        records.push_back(std::move(record));
    }
    metadata["rows"] = result["rows"].size();
    if (has_columns) metadata["columns"] = result["columns"].size();
    else if (!result["rows"].empty()) {
        std::set<std::string> names;
        for (const auto & row : result["rows"]) for (const auto & field : row.items()) names.insert(field.key());
        metadata["columns"] = names.size();
    }
    for (const auto * field : {"scanned_rows", "row_count", "scan_truncated", "result_truncated"})
        if (result.contains(field)) metadata[field] = result[field];
    auto view = result;
    view.erase("rows"); view.erase("columns");
    for (const auto * field : {"scanned_rows", "row_count", "scan_truncated", "result_truncated"}) view.erase(field);
    view["metadata"] = std::move(metadata); view["records"] = std::move(records);
    return view;
}
