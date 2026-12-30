#pragma once
// Source selectors are authority references, never filesystem paths. The host
// resolves them once per composite call; child adapters retain that binding.
#include <string>
inline bool common_tool_uses_project_source(const std::string & name) {
    return name.rfind("code.", 0) == 0 || name.rfind("repository.", 0) == 0 ||
        name.rfind("debug.", 0) == 0 || name.rfind("workspace.", 0) == 0 || name.rfind("development.", 0) == 0 ||
        name == "dataset.open" || name == "diagnostics.native_crash" || name == "diagnostics.symbol" ||
        name == "diagnostics.references" || name == "diagnostics.call_hierarchy";
}
inline bool common_tool_accepts_project_source(const std::string & name) {
    return common_tool_uses_project_source(name) || name.rfind("graph.", 0) == 0 || name == "context.resolve";
}

#include <nlohmann/json.hpp>
struct common_project_source_request {
    bool required = false;
    std::string source_id;
    std::string analysis_profile;
};
// Validate one source selection across authorized composite source requests.
inline bool common_project_source_request_from_json(const std::string & name,
        const nlohmann::ordered_json & arguments, common_project_source_request & result, std::string & error) {
    result = {};
    const auto merge = [&](const nlohmann::ordered_json & value) {
        for (const auto * key : {"source_id", "analysis_profile"}) {
            if (!value.contains(key)) continue;
            if (!value[key].is_string()) { error = "Source selectors must be strings."; return false; }
            auto & current = std::string(key) == "source_id" ? result.source_id : result.analysis_profile;
            const auto selected = value[key].get<std::string>();
            if (!current.empty() && current != selected) { error = "A composite call must use one source and analysis profile."; return false; }
            current = selected; result.required = true;
        }
        return true;
    };
    if (!merge(arguments)) return false;
    // Retained crash bytes belong to the receipt's resource scope. They do not
    // require a live repository or an unrelated current source selection.
    const bool retained_crash = name == "diagnostics.native_crash" && arguments.contains("receipt_ref");
    result.required = result.required || (common_tool_uses_project_source(name) && !retained_crash) ||
        (name == "graph.source" && arguments.value("source", std::string{}) == "code");
    if (name == "context.resolve" && arguments.contains("sources") && arguments["sources"].is_array()) {
        for (const auto & child : arguments["sources"]) {
            if (!child.is_object() || !common_tool_uses_project_source(child.value("tool", std::string{}))) continue;
            const bool receipt_child = child.value("tool", std::string{}) == "diagnostics.native_crash" &&
                child.contains("arguments") && child["arguments"].is_object() && child["arguments"].contains("receipt_ref");
            result.required = result.required || !receipt_child;
            if (child.contains("arguments") && child["arguments"].is_object() && !merge(child["arguments"])) return false;
        }
    }
    error.clear(); return true;
}
