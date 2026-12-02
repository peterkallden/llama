#pragma once

#include "agent/tooling/adapters/families/repository-adapters.h"
#include "agent/tooling/adapters/support/adapter-support.h"
#include <algorithm>
#include <map>
#include <set>
#include "agent/tooling/schema/tool-schema-compact.h"

// A projection of retained observations, never a second analysis or safety verdict.
inline common_adapter_json common_change_impact_projection(const common_adapter_json & brief,
        const common_adapter_json & roles) {
    using json = common_adapter_json;
    std::map<std::string, json> nodes;
    json edges = json::array();
    const auto & target = brief.at("target");
    const auto target_id = "function:" + target.at("path").get<std::string>() + ":" +
        std::to_string(target.value("line", 0)) + ":" + std::to_string(target.value("column", 0));
    nodes[target_id] = {{"name", target.at("symbol")}, {"path", target.at("path")},
        {"line", target.value("line", 0)}, {"column", target.value("column", 0)}};
    for (const auto & evidence : brief.at("evidence")) {
        const auto & observation = evidence.at("observation");
        if (!observation.contains("visualization")) continue;
        const auto & graph = observation.at("visualization");
        for (const auto & node : graph.value("nodes", json::array())) {
            const auto id = node.value("id", std::string{});
            const auto column = id.rfind(':'), line = column == std::string::npos ? column : id.rfind(':', column - 1);
            if (id.rfind("function:", 0) != 0 || line == std::string::npos || line <= 9) continue;
            const auto label = node.value("label", id);
            const auto separator = label.rfind(" @ ");
            // Locations are already validated by the call-relationship adapter.
            nodes[id] = {{"name", separator == std::string::npos ? label : label.substr(0, separator)},
                {"path", id.substr(9, line - 9)}, {"line", std::stoi(id.substr(line + 1, column - line - 1))},
                {"column", std::stoi(id.substr(column + 1))}};
        }
        for (auto edge : graph.value("edges", json::array())) {
            edge["evidence_ref"] = evidence.at("id");
            edges.push_back(std::move(edge));
        }
    }
    json symbols = json::array(), calls = json::array();
    std::map<std::string, std::string> ids;
    auto symbol = [&](const std::string & id, json node) {
        const auto path = node.at("path").get<std::string>();
        const auto role = roles.contains(path) ? roles.at(path) : json{{"role", "unknown"}, {"basis", "metadata_unavailable"}};
        node["id"] = ids[id] = "F" + std::to_string(ids.size() + 1);
        node["role"] = role.at("role"); node["role_basis"] = role.at("basis");
        symbols.push_back(std::move(node));
    };
    symbol(target_id, nodes.at(target_id));
    for (const auto & entry : nodes) if (entry.first != target_id) symbol(entry.first, entry.second);
    std::set<std::pair<std::string, std::string>> seen;
    for (const auto & edge : edges) {
        const auto from = edge.value("source", std::string{}), to = edge.value("target", std::string{});
        if (!ids.count(from) || !ids.count(to) || !seen.emplace(from, to).second) continue;
        const auto role_of = [&](const std::string & id) {
            const auto path = nodes.at(id).at("path").get<std::string>();
            return roles.contains(path) ? roles.at(path).value("role", std::string("unknown")) : "unknown";
        };
        const auto a = role_of(from), b = role_of(to);
        calls.push_back({{"from", ids.at(from)}, {"to", ids.at(to)},
            {"role", a == "library" || b == "library" ? "library" : a == "project" && b == "project" ? "project" : "unknown"},
            {"relation", edge.value("relation", std::string("static_call"))},
            {"evidence_ref", edge.at("evidence_ref")}, {"sites", edge.value("provenance_refs", json::array())}});
    }
    return {{"target", "F1"}, {"resolution", target.at("resolution")}, {"symbols", symbols}, {"calls", calls}};
}

// Keep compact candidate identity and provenance without duplicating source text.
inline common_adapter_json common_change_impact_test_summary(const common_adapter_json & tests, bool excerpts) {
    using json = common_adapter_json;
    if (!tests.is_object() || tests.value("status", std::string{}) == "not_requested") return tests;
    std::map<std::pair<std::string, int>, json> candidates;
    auto add = [&](const json & location, const std::string & basis, const std::string & evidence) {
        const auto path = location.value("path", std::string{});
        const int line = location.value("line", 0);
        if (path.empty() || line < 1) return;
        auto & item = candidates[{path, line}];
        if (item.is_null()) item = {{"path", path}, {"line", line}, {"bases", json::array()}, {"evidence_refs", json::array()}};
        for (const auto & pair : {std::make_pair("bases", basis), std::make_pair("evidence_refs", evidence)})
            if (!pair.second.empty() && std::find(item[pair.first].begin(), item[pair.first].end(), pair.second) == item[pair.first].end())
                item[pair.first].push_back(pair.second);
        if (excerpts) {
            if (location.contains("context")) item["excerpt"] = location["context"];
            else if (location.contains("preview")) item["excerpt"] = location["preview"];
        }
    };
    for (const auto & item : tests.value("matches", json::array())) add(item, "text_match", tests.value("evidence_ref", std::string{}));
    for (const auto & item : tests.value("semantic_reference_candidates", json::array()))
        if (item.contains("location")) add(item["location"], "semantic_reference", item.value("evidence_ref", std::string{}));
    json result = {{"candidates", json::array()}, {"complete", false},
        {"text_search_complete", tests.value("complete", false)}, {"semantic_coverage", "unknown"},
        {"truncated", tests.value("truncated", false)},
        {"details", "full_evidence_resource"}};
    for (const auto & item : candidates) result["candidates"].push_back(item.second);
    result["count"] = result["candidates"].size();
    return result;
}

// Only used for an explicit JSON opt-out; the legacy default remains unchanged.
inline void common_change_impact_omit_excerpts(common_adapter_json & value) {
    if (value.is_array()) { for (auto & item : value) common_change_impact_omit_excerpts(item); }
    else if (value.is_object()) {
        for (const auto * key : {"lines", "context", "preview", "source_line"}) value.erase(key);
        if (value.contains("context_status")) value["context_status"] = "not_included";
        for (auto & item : value.items()) common_change_impact_omit_excerpts(item.value());
    }
}

// Supply data and x-agent-flat annotations to the shared compact renderer.
inline std::string common_change_impact_dsl(const common_adapter_json & brief,
        const common_adapter_json & projection, bool compact, const std::string & evidence_uri) {
    using json = common_adapter_json;
    json view = {{"schema", "impact.v1"}, {"source", brief.value("project_source", json(nullptr))},
        {"revision", brief.at("source").value("revision", json(nullptr))}, {"target", projection.at("target")},
        {"resolution", projection.at("resolution")}, {"resource_ref", evidence_uri},
        {"coverage", brief.at("coverage")}, {"index_statuses", brief.value("index_statuses", json::array())},
        {"symbols", json::array()}, {"calls", json::array()}};
    for (const auto & node : projection.at("symbols"))
        if (!compact || node.at("role") != "library" || node.at("id") == "F1") view["symbols"].push_back(node);
    size_t library = 0;
    for (const auto & role : {"project", "unknown", "library"}) for (const auto & call : projection.at("calls")) {
        if (call.at("role") != role) continue;
        if (compact && call.at("role") == "library") { ++library; continue; }
        view["calls"].push_back(call);
    }
    view["library_calls"] = {{"omitted", library}, {"details", evidence_uri}};
    view["test_candidates"] = compact ? common_change_impact_test_summary(brief.at("test_candidates"),
        brief.value("include_excerpts", false)) : brief.at("test_candidates");
    if (compact && brief.value("include_excerpts", false)) {
        for (const auto & item : brief.at("evidence")) if (item.value("tool", std::string{}) == "repository.read") {
            view["target_excerpt"] = {{"evidence_ref", item["id"]}, {"lines", item["observation"].value("lines", json::array())}};
            break;
        }
    }
    if (compact) {
        view["coverage"] = {{"complete", false}, {"revision_bound", false},
            {"limitation_count", brief.at("knowledge_gaps").size()}, {"details", evidence_uri}};
        json statuses = json::array();
        for (const auto & item : view["index_statuses"]) {
            auto found = std::find_if(statuses.begin(), statuses.end(), [&](const auto & other) { return other["status"] == item["status"]; });
            if (found == statuses.end()) statuses.push_back({{"status", item["status"]}, {"evidence_refs", json::array({item["evidence_ref"]})}});
            else (*found)["evidence_refs"].push_back(item["evidence_ref"]);
        }
        view["index_statuses"] = std::move(statuses);
    } else view["knowledge_gaps"] = brief.at("knowledge_gaps");
    view["sections"] = json::array();
    for (const auto & section : brief.at("sections")) {
        if (!compact) view["sections"].push_back(section);
        else view["sections"].push_back({{"evidence_ref", section.at("evidence_ref")}, {"tool", section.at("tool")},
            {"complete", section.at("complete")}, {"truncated", section.at("truncated")},
            {"continuation_count", section.at("continuations").size()}, {"details", evidence_uri}});
    }
    const auto directive = [](const char * name, const json & slots) {
        return json{{"type", "array"}, {"x-agent-flat", {{"directive", name}, {"positional", slots}}}};
    };
    json schema = {{"type", "object"}, {"properties", {
        {"symbols", directive("symbol", {"id", "name", "path", "line", "column", "role", "role_basis"})},
        {"calls", directive("call", {"from", "to", "role", "relation", "evidence_ref", "sites"})}}}};
    std::string error;
    return common_render_flat_tool_result("code.change_impact", schema.dump(), view.dump(), error);
}
