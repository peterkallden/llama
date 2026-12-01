#pragma once

#include "agent/tooling/adapters/families/graph-adapters.h"
#include "utf8-bounds.h"
#include "agent/tooling/adapters/families/change-impact-presentation.h"
#include "hash/hash.h"
#include <ctime>
#include <memory>

// Compose existing read adapters with the same host scope and repository binding.
inline common_tool_execution_result common_change_impact(const common_native_tool_bindings & bindings,
        const common_adapter_json & args, uint32_t timeout_ms, bool collect_impact = true) {
    using json = common_adapter_json;
    common_tool_catalog catalog;
    common_tool_bootstrap_result boot;
    std::string error;
    if (!catalog.bootstrap("code-analysis", boot, error))
        return common_adapter_execution_failure("tool.code.change_impact.catalog", error, "Analysis catalog unavailable.");
    common_tool_registry tools;
    for (const char * name : {"code.symbols", "code.references", "code.impact", "repository.read", "repository.search", "graph.find", "graph.search"}) {
        const auto * definition = catalog.find_definition(name);
        bool installed = false;
        if (!definition) continue;
        if (std::string(name).find("code.") == 0)
            common_try_register_code_tool_adapter(*definition, bindings, tools, installed, error);
        else if (std::string(name).find("repository.") == 0)
            common_try_register_repository_tool_adapter(*definition, bindings, tools, installed, error);
        else common_try_register_graph_tool_adapter(*definition, bindings, tools, installed, error);
    }
    const auto started = std::chrono::steady_clock::now();
    size_t requests = 0, retained = 0;
    json gaps = json::array(), evidence = json::array(), sections = json::array();
    auto query = [&](const std::string & name, const json & input) -> json {
        if (++requests > 12 || std::chrono::steady_clock::now() - started >= std::chrono::milliseconds(timeout_ms)) {
            gaps.push_back({{"tool", name}, {"reason", "shared_query_budget_exhausted"}}); return nullptr;
        }
        const auto query_started = std::chrono::steady_clock::now();
        const auto result = tools.execute({name, input.dump()});
        if (!result.ok) {
            json gap = {{"tool", name}, {"reason", "unavailable_or_failed"},
                {"failure", {{"code", result.failure_code.substr(0, common_utf8_prefix_bytes(result.failure_code, 256))},
                    {"class", common_tool_failure_class_name(result.failure_class)},
                    {"retryable", result.retryable}, {"summary", result.safe_summary.substr(0, common_utf8_prefix_bytes(result.safe_summary, 512))}}}};
            const size_t bytes = gap.dump().size();
            if (bytes <= 48000 - retained) { retained += bytes; gaps.push_back(std::move(gap)); }
            else gaps.push_back({{"tool", name}, {"reason", "child_failure_output_budget"}});
            return nullptr;
        }
        const auto output = json::parse(result.output, nullptr, false);
        if (!output.is_object() || result.output.size() > 48000 - retained) {
            gaps.push_back({{"tool", name}, {"reason", "invalid_result_or_output_budget"}}); return nullptr;
        }
        sections.push_back({{"tool", name}, {"elapsed_ms", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - query_started).count()}, {"evidence_ref", "e" + std::to_string(evidence.size() + 1)},
            {"complete", output.value("complete", false)}, {"truncated", output.value("truncated", false)},
            {"limitations", output.value("limitations", json::array())},
            {"continuations", output.value("continuations", json::array())}});
        if (output.value("truncated", false) || (output.contains("complete") && !output.value("complete", false)))
            gaps.push_back({{"tool", name}, {"reason", "partial_child_coverage"}, {"section", sections.size() - 1}});
        retained += result.output.size();
        evidence.push_back({{"id", "e" + std::to_string(evidence.size() + 1)}, {"tool", name}, {"arguments", input}, {"observation", output}});
        return output;
    };
    const auto path = args.at("path").get<std::string>();
    const auto symbol = args.at("symbol").get<std::string>();
    const auto before = common_repository_observation(bindings.repository_root, path);
    auto definitions = query("code.symbols", {{"symbol", symbol}, {"path_hint", path}, {"max_results", 16}});
    json target = {{"path", path}, {"symbol", symbol}, {"resolution", "unresolved"}};
    if (args.contains("line")) {
        target["line"] = args["line"];
        if (args.contains("column")) target["column"] = args["column"];
        target["resolution"] = "explicit_location";
    } else if (definitions.is_object() && definitions.value("semantic", false) && definitions.contains("items")) {
        json matches = json::array();
        for (const auto & item : definitions["items"])
            if (item.value("path", std::string{}) == path && item.value("name", std::string{}) == symbol) matches.push_back(item);
        if (matches.size() == 1 && matches[0].contains("line") && definitions.value("complete", false) && !definitions.value("truncated", true)) {
            target["line"] = matches[0]["line"];
            if (matches[0].contains("column")) target["column"] = matches[0]["column"];
            target["resolution"] = "unique_semantic_definition";
        } else { target["candidates"] = matches; gaps.push_back({{"reason", "ambiguous_or_incomplete_symbol_resolution"}}); }
    }
    const int line = target.value("line", 1);
    const auto read_args = json{{"path", path}, {"start_line", std::max(1, line - 3)}, {"end_line", line + 12}};
    const auto source = query("repository.read", read_args);
    json affected = json::array(), referenced_tests = json::array();
    if (collect_impact && target.contains("line")) {
        json location = {{"symbol", symbol}, {"path_hint", path}, {"line", target["line"]}};
        if (target.contains("column")) location["column"] = target["column"];
        auto refs = location; refs["max_results"] = 16; refs["include_context"] = true;
        const auto references = query("code.references", refs);
        if (references.is_object() && references.value("semantic", false))
            for (const auto & item : references.value("items", json::array())) {
                const auto file = item.value("path", std::string{});
                if (file.compare(0, 6, "tests/") == 0)
                    referenced_tests.push_back({{"location", item}, {"evidence_ref", "e" + std::to_string(evidence.size())},
                        {"basis", "semantic_reference_in_tests_directory"}});
            }
        // Reserve separate traversal budgets so outgoing library calls cannot crowd out callers.
        std::set<std::string> seen;
        for (const auto * direction : {"callers", "callees"}) {
            auto impact = location; impact["direction"] = direction;
            impact["max_depth"] = args.value("max_depth", 2); impact["max_nodes"] = 12; impact["max_edges"] = 16;
            const auto calls = query("code.impact", impact);
            if (calls.is_object() && calls.contains("visualization"))
                for (auto node : calls["visualization"].value("nodes", json::array())) {
                    const auto id = node.value("id", std::string{});
                    if (!seen.insert(id).second) continue;
                    node["discovery_direction"] = direction;
                    node["evidence_ref"] = "e" + std::to_string(evidence.size());
                    affected.push_back(std::move(node));
                }
        }
    } else if (collect_impact) gaps.push_back({{"reason", "provide_explicit_line_and_column_for_relationship_analysis"}});
    const auto basename = std::filesystem::path(path).filename().generic_string();
    auto knowledge = collect_impact ? query("graph.find", {{"query", basename}, {"limit", 8}}) : json(nullptr);
    if (knowledge.is_object() && knowledge.contains("nodes") && knowledge["nodes"].is_array()) {
        json matched = json::array();
        for (const auto & node : knowledge["nodes"])
            if (node.value("path", std::string{}) == path) matched.push_back(node);
        knowledge["nodes"] = std::move(matched);
        knowledge["matching"] = "exact_repository_path";
    }
    if (knowledge.is_object() && knowledge.contains("nodes") && knowledge["nodes"].is_array()) {
        size_t expanded = 0;
        for (const auto & node : knowledge["nodes"]) {
            if (++expanded > 2) break;
            if (node.contains("id") && node["id"].is_string())
                query("graph.search", {{"from", node["id"]}, {"limit", 4}});
        }
    }
    auto tests = collect_impact ? query("repository.search", {{"query", symbol}, {"path", "tests"}, {"max_results", 8}, {"context_lines", 2}}) : json(nullptr);

    if (tests.is_object()) tests["semantic_reference_candidates"] = referenced_tests;

    const auto after_source = query("repository.read", read_args);
    const auto after = common_repository_observation(bindings.repository_root, path);
    const bool unchanged = source.is_object() && after_source.is_object() && source.contains("sha256") &&
        after_source.contains("sha256") && source["sha256"] == after_source["sha256"] &&
        before.value("status", std::string{}) == "observed" && after.value("status", std::string{}) == "observed" &&
        before["revision"] == after["revision"];
    gaps.push_back({{"reason", "Project-wide semantic index coverage and freshness are unknown; source checks are not an atomic snapshot."}});
    if (collect_impact) gaps.push_back({{"reason", "Contracts require interpretation. Test candidates are text matches under tests, not verified test coverage; tests in other directories are not searched."}});
    if (!collect_impact) gaps.push_back({{"reason", "Contract collection reads only the bounded target excerpt and symbol candidates; callers, tests and saved graph notes are not collected."}});
    json brief = {{"schema", "code-change-impact.v1"}, {"target", target},
        {"intent", args.value("intent", std::string{})}, {"affected_symbols", affected},
        {"contracts", json::array()}, {"test_candidates", tests}, {"knowledge_candidates", knowledge},
        {"knowledge_gaps", gaps}, {"evidence", evidence}, {"source", before}, {"source_after", after},
        {"target_content_unchanged_during_query", unchanged}, {"queries_used", requests},
        {"sections", sections},
        {"coverage", {{"complete", false}, {"revision_bound", false}, {"limitations", gaps}}}};
    brief["index_statuses"] = json::array();
    for (const auto & item : evidence) if (item["observation"].contains("index_status"))
        brief["index_statuses"].push_back({{"evidence_ref", item["id"]}, {"status", item["observation"]["index_status"]}});
    if (!bindings.project_source.is_null()) brief["project_source"] = bindings.project_source;
    if (!collect_impact || args.value("output_format", std::string("json")) == "json") return common_adapter_success_json(brief);

    std::set<std::string> paths;
    for (const auto & item : evidence) if (item["observation"].contains("visualization"))
        for (const auto & node : item["observation"]["visualization"].value("nodes", json::array())) {
            const auto id = node.value("id", std::string{});
            const auto column = id.rfind(':'), line = column == std::string::npos ? column : id.rfind(':', column - 1);
            if (id.rfind("function:", 0) == 0 && line != std::string::npos && line > 9) paths.insert(id.substr(9, line - 9));
        }
    paths.insert(path);
    brief["presentation"] = common_change_impact_projection(brief,
        common_repository_path_roles(bindings.repository_root, {paths.begin(), paths.end()}));
    std::vector<common_runtime_resource_ref> resources;
    auto retain = [&](const std::string & text, const std::string & mime, const std::string & extension) {
        agent_resource_put_request put;
        put.name = "change-impact-" + hash_sha256_hex(text.data(), text.size()).substr(0, 20) + extension;
        put.description = "Bounded change-impact evidence; observations do not establish execution or safety.";
        put.mime_type = mime; put.text = text;
        put.scope = bindings.tool_scope.project_id.empty() ? common_runtime_resource_scope::session : common_runtime_resource_scope::project;
        put.source_provider = "native"; put.source_tool = "code.change_impact";
        put.created_at = static_cast<int64_t>(std::time(nullptr));
        put.metadata.purpose = "code_change_impact_evidence";
        put.metadata.content_hash = "sha256:" + hash_sha256_hex(text.data(), text.size());
        apply_agent_resource_runtime(bindings.resource_runtime, put);
        agent_resource_descriptor descriptor;
        if (!bindings.resource_runtime.store->put_text(put, descriptor, error) || descriptor.uri.empty()) return std::string{};
        resources.push_back(descriptor);
        return descriptor.uri;
    };
    const auto raw_uri = retain(brief.dump(), "application/json", ".json");
    if (raw_uri.empty()) return common_adapter_execution_failure("tool.code.change_impact.store_failed", error, "Change-impact evidence could not be retained.");
    const auto full_dsl = common_change_impact_dsl(brief, brief["presentation"], false, raw_uri);
    if (full_dsl.empty()) return common_adapter_execution_failure("tool.code.change_impact.projection_failed", "flat result budget or schema invalid", "The compact result could not be rendered.");
    const auto compact_dsl = common_change_impact_dsl(brief, brief["presentation"], true, raw_uri);
    if (compact_dsl.empty()) return common_adapter_execution_failure("tool.code.change_impact.projection_failed", "flat result budget or schema invalid", "The compact result could not be rendered.");
    const auto dsl_uri = retain(full_dsl, "text/plain", ".dsl");
    if (dsl_uri.empty()) return common_adapter_execution_failure("tool.code.change_impact.store_failed", error, "Change-impact DSL could not be retained.");
    auto result = common_adapter_success_json({{"schema", "code-change-impact-compact.v1"},
        {"dsl", compact_dsl},
        {"resource_ref", raw_uri}, {"raw_dsl_ref", dsl_uri}, {"coverage", brief["coverage"]}});
    result.resource_refs = std::move(resources);
    return result;
}
