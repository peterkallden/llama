#pragma once

#include "agent/tooling/adapters/support/adapter-support.h"
#include "agent/tooling/adapters/families/diagnostics-adapters.h"
#include <ctime>
#include <sstream>
#include <set>
#include <map>
#include <algorithm>
#include "failure-identity.h"

inline common_tool_execution_result common_failure_summary(const common_native_tool_bindings & bindings,
        const common_adapter_json & args) {
    using json = common_adapter_json;
    if (!bindings.resource_runtime.store)
        return common_adapter_execution_failure("tool.diagnostics.failure_summary.unavailable", "resource store unavailable", "Execution receipts are unavailable.");
    auto & store = *bindings.resource_runtime.store;
    const auto authority = make_agent_resource_read_authority(bindings.resource_runtime, std::time(nullptr));
    auto read = [&](const std::string & uri, size_t limit, std::string & text, std::string & error) {
        agent_resource_descriptor descriptor;
        if (!store.stat(uri, authority, descriptor, error)) return false;
        if (descriptor.size_bytes > limit) { error = "resource exceeds diagnostic budget"; return false; }
        std::string bytes;
        if (!store.read_bytes(uri, authority, limit + 1, bytes, error)) return false;
        if (bytes.size() > limit) { error = "resource exceeds diagnostic budget"; return false; }
        text.assign(bytes.begin(), bytes.end()); return true;
    };
    common_tool_catalog catalog; common_tool_bootstrap_result boot; std::string error;
    if (!catalog.bootstrap("analysis", boot, error))
        return common_adapter_execution_failure("tool.diagnostics.failure_summary.catalog", error, "Diagnostic catalog unavailable.");
    common_tool_registry parsers;
    for (const auto * name : {"diagnostics.compile", "diagnostics.test_failures"}) {
        bool installed = false;
        common_try_register_diagnostics_tool_adapter(*catalog.find_definition(name), bindings, parsers, installed, error);
    }
    auto summarize = [&](const std::string & uri, json & output) {
        agent_resource_descriptor receipt_descriptor;
        if (!store.stat(uri, authority, receipt_descriptor, error)) return false;
        if (receipt_descriptor.metadata.purpose != "development_execution_receipt" ||
                receipt_descriptor.lineage.derivation != "development-execution-receipt:v1") {
            error = "resource is not a retained development execution receipt"; return false;
        }
        std::string text;
        if (!read(uri, 262144, text, error)) return false;
        const auto receipt = json::parse(text, nullptr, false);
        if (!receipt.is_object() || receipt.value("schema", std::string{}) != "development-execution-receipt.v1") {
            error = "expected a development execution receipt"; return false;
        }
        output = {{"receipt_ref", uri}, {"observations", json::array()}, {"coverage_gaps", json::array()}};
        for (const auto * key : {"artifacts", "image", "execution_class", "backend_execution_id", "artifact_retention_errors", "output_retention_errors", "source_snapshot", "logical_target", "configuration", "test_filter", "status", "exit_code", "started_at", "completed_at", "lifecycle"})
            if (receipt.contains(key)) output[key] = receipt[key];
        if (receipt.contains("source_snapshot") && receipt["source_snapshot"].is_object() && receipt.contains("logical_target")) {
            const auto operation = receipt.value("operation_id", "");
            const auto snapshot = receipt["source_snapshot"].value("resource_uri", "");
            const auto lifecycle = receipt.value("lifecycle", json::object());
            if (!snapshot.empty() && (operation.rfind("development.build/", 0) == 0 || operation.rfind("development.test/", 0) == 0)) {
                const bool test = operation.rfind("development.test/", 0) == 0;
                json replay = {{"target", receipt["logical_target"]}, {"source_snapshot_ref", snapshot}};
                if (!receipt.value("configuration", "").empty()) replay["configuration"] = receipt["configuration"];
                if (test && !receipt.value("test_filter", "").empty()) replay["filter"] = receipt["test_filter"];
                if (!test && lifecycle.is_object() && lifecycle.contains("unit") && lifecycle["unit"] != ".") replay["unit"] = lifecycle["unit"];
                if(!test && lifecycle.is_object() && lifecycle.contains("preset") && lifecycle["preset"].is_string()) replay["preset"]=lifecycle["preset"];
                const auto workspace = receipt.value("workspace_id", "");
                const auto marker = workspace.rfind(":source:");
                if (marker != std::string::npos) replay["source_id"] = workspace.substr(marker + 8);
                if (!test) output["debug_replay"] = {
                    {"tool", "debug.start"}, {"receipt_ref", uri},
                    {"source", "retained_snapshot_rebuild"},
                    {"requires_retained_binary", false}, {"execution_authorized", false},
                    {"required_choices", json::array({"adapter", "program"})},
                    {"program_base", "generated_lifecycle_tree"},
                    {"guidance", "debug.start rebuilds from this source-bound receipt. Select a configured adapter and a program relative to the generated lifecycle tree. The old container binary need not survive. configured_not_probed is not an observed adapter failure; launch validates availability under current policy."}};
                output["reproduction"] = {{"tool", test ? "development.test" : "development.build"}, {"arguments", replay},
                    {"execution_authorized", false}, {"limitations", json::array({"Rebuilds from the retained snapshot; this is not binary replay. Resolve the current route and policy before execution. For repair verification use the new complete snapshot and preserve the original receipt for comparison."})}};
            }
        }
        if (output.contains("artifacts") && output["artifacts"].size() > 16) {
            output["artifact_count"] = output["artifacts"].size();
            output["artifacts"].erase(output["artifacts"].begin() + 16, output["artifacts"].end());
            output["coverage_gaps"].push_back("Artifact preview limited to 16 entries; read the retained receipt for the full manifest.");
        }
        output["crash_analysis_candidates"] = json::array();
        auto outputs = receipt.value("output_resources", json::array());
        for (const auto & artifact : receipt.value("artifacts", json::array())) {
            const auto name = artifact.value("name", std::string{});
            if (artifact.value("mime_type", "") == "application/vnd.llama-agent.native-crash-bundle+json")
                output["crash_analysis_candidates"].push_back({{"tool", "diagnostics.native_crash"},
                    {"arguments", {{"receipt_ref", uri}, {"bundle", name}}}, {"execution_authorized", false}});
            if (name.size() >= 4 && name.substr(name.size()-4) == ".log") outputs.push_back(artifact);
        }
        size_t count = 0, remaining_bytes = 128 * 1024;
        output["evidence_sources"] = json::array();
        output["outcome"] = receipt.value("status", "unknown");

        output["omitted_evidence_source_count"] = 0;
        for (const auto & resource : outputs) {
            if (output["evidence_sources"].size() >= 32) {
                output["omitted_evidence_source_count"] = output["omitted_evidence_source_count"].get<size_t>() + 1;
                continue;
            }
            const auto ref = resource.value("uri", std::string{});
            agent_resource_descriptor descriptor;
            if (!store.stat(ref, authority, descriptor, error)) {
                output["evidence_sources"].push_back({{"uri", ref}, {"read", false}});
                output["coverage_gaps"].push_back("Referenced output is unavailable in this scope: " + ref);
                continue;
            }
            const size_t limit = std::min({descriptor.size_bytes, size_t(32768), remaining_bytes});
            const size_t offset = descriptor.size_bytes - limit;
            json evidence = {{"uri", ref}, {"size_bytes", descriptor.size_bytes},
                {"offset", offset}, {"read_bytes", 0}, {"complete", false}};
            if (descriptor.size_bytes == 0) {
                evidence["complete"] = true; output["evidence_sources"].push_back(evidence); continue;
            }
            if (++count > 8 || !limit) {
                output["evidence_sources"].push_back(evidence);
                output["coverage_gaps"].push_back("Output retained but not parsed within the diagnostic budget: " + ref);
                continue;
            }
            if (!store.read_bytes_range(ref, authority, offset, limit, text, error)) {
                output["evidence_sources"].push_back(evidence);
                output["coverage_gaps"].push_back("Referenced output could not be read: " + ref);
                continue;
            }
            remaining_bytes -= text.size();
            evidence["read_bytes"] = text.size(); evidence["complete"] = offset == 0 && text.size() == descriptor.size_bytes;
            output["evidence_sources"].push_back(evidence);
            if (offset) output["coverage_gaps"].push_back("Only the retained output tail was parsed: " + ref);
            if (offset) {
                const auto newline = text.find('\n');
                text = newline == std::string::npos ? std::string{} : text.substr(newline + 1);
            }
            const auto parsed = json::parse(text, nullptr, false);
            json streams = json::array();
            if (parsed.is_object() && parsed.value("schema", "") == "development-lifecycle.v1" && parsed.contains("stages") && parsed["stages"].is_array()) {
                for (const auto & stage : parsed["stages"]) streams.push_back({{"phase", stage.value("phase", "unknown")}, {"text", stage.value("output_tail", "")}, {"compiler", stage.value("compiler_output", "")}});
            } else streams.push_back({{"phase", "unknown"}, {"text", text}});
            for (const auto & stream : streams) {
                auto contents = stream["text"].get<std::string>();
                // Log bytes stay exact in the resource; parsers see valid text.
                contents = json::parse(json(contents).dump(-1, ' ', false, json::error_handler_t::replace)).get<std::string>();
                std::istringstream input_lines(contents); std::string line, safe_text;
                while (std::getline(input_lines, line)) {
                    if (line.size() > 8192) { output["coverage_gaps"].push_back("Oversized log line omitted; read the retained resource."); continue; }
                    safe_text += line + "\n";
                }
                contents = std::move(safe_text);
                const auto structured=stream.value("compiler",std::string{});
                const auto compiler_input=structured.empty()?contents:structured;
                const auto compile = parsers.execute({"diagnostics.compile", json{{"output", compiler_input.empty() ? "\n" : compiler_input}}.dump()});
                const auto tests = parsers.execute({"diagnostics.test_failures", json{{"result", contents.empty() ? "\n" : contents}}.dump()});
                if (!compile.ok || !tests.ok) { error = "diagnostic parser failed"; return false; }
                const auto compiler_report = json::parse(compile.output), test_report = json::parse(tests.output);
                std::set<std::string> kinds;
                if (receipt.value("status", "") == "timed_out") kinds.insert("timeout");
                for (const auto & diagnostic : compiler_report["diagnostics"])
                    if (diagnostic.value("severity", "") == "error" || diagnostic.value("severity", "") == "fatal error") kinds.insert("compile_failure");
                for (const auto & group : test_report["failure_groups"]) kinds.insert(group.value("classification", "test_failure"));
                output["observations"].push_back({{"resource_ref", ref}, {"phase", stream["phase"]}, {"compiler", compiler_report},
                    {"failure_groups", test_report}, {"failure_categories", kinds},
                    {"category_basis", "observed status and parsers, not causal ranking"}, {"ordering", "within_stream_only"}});
            }
        }
        output["coverage_gaps"].push_back("Retained output may be an excerpt; stream order is not causal order. No root cause is inferred.");
        if (outputs.empty()) output["coverage_gaps"].push_back("No retained output resources.");
        return true;
    };
    json current, previous = nullptr;
    if (!summarize(args.at("receipt_ref").get<std::string>(), current) ||
            (args.contains("previous_receipt_ref") && !summarize(args.at("previous_receipt_ref").get<std::string>(), previous)))
        return common_adapter_execution_failure("tool.diagnostics.failure_summary.invalid_receipt", error, "Receipt or referenced output could not be read in the current scope.");
    json comparison = nullptr;
    if (previous.is_object()) {
        auto keys = [](const json & report) {
            std::set<std::string> result;
            for (const auto & stream : report["observations"]) {
                for (const auto & entry : stream["compiler"]["diagnostics"]) {
                    result.insert(json{{"identity", common_failure_identity(entry, "compiler")},
                        {"kind", "compiler"}, {"message", entry.value("message", "")},
                        {"path", entry.value("path", "")}}.dump());
                }
                for (const auto & entry : stream["failure_groups"]["failure_groups"]) {
                    // Group messages are intentionally broad. Compare the original
                    // examples so distinct files/assertion values do not collapse.
                    for (const auto & example : entry.value("examples", json::array())) {
                        json record = {{"message", example}, {"origin", entry.value("classification", "test_failure")}};
                        result.insert(json{{"identity", common_failure_identity(record, "test")},
                            {"kind", "test"}, {"message", example}}.dump());
                    }
                }
            }
            return result;
        };
        const auto keyed = [&](const json & report) {
            std::map<std::string, json> values;
            for (const auto & text : keys(report)) {
                const auto record = json::parse(text); values[record.at("identity").get<std::string>()] = record;
            }
            return values;
        };
        auto now = keyed(current), old = keyed(previous);
        comparison = {{"added", json::array()}, {"removed", json::array()}, {"persisting", json::array()},
            {"identity_version", "failure:v1"}};
        for (const auto & item : now) comparison[old.count(item.first) ? "persisting" : "added"].push_back(item.second);
        for (const auto & item : old) if (!now.count(item.first)) comparison["removed"].push_back(item.second);
        comparison["same_context"] = current.contains("source_snapshot") && current["source_snapshot"].is_object() && previous.contains("source_snapshot") && previous["source_snapshot"].is_object() && current.value("source_snapshot", json(nullptr)) == previous.value("source_snapshot", json(nullptr)) &&
            current.value("logical_target", json(nullptr)) == previous.value("logical_target", json(nullptr)) &&
            current.value("configuration", json(nullptr)) == previous.value("configuration", json(nullptr)) &&
            current.value("test_filter", json(nullptr)) == previous.value("test_filter", json(nullptr));
        comparison["interpretation"] = "Removed diagnostics are absent from retained output, not proof of a repaired cause.";
    }
    const json response = {{"schema", "failure-summary.v1"}, {"current", current}, {"previous", previous},
        {"comparison", comparison}, {"hypotheses", json::array()}, {"complete", false}};
    auto bounded = response;
    if (bounded.dump().size() > 60000) {
        bounded["comparison"] = nullptr;
        for (const auto * name : {"current", "previous"}) if (bounded[name].is_object()) {
            bounded[name]["observations"] = json::array();
            bounded[name]["coverage_gaps"].push_back("Parsed detail exceeded the response budget; read the linked retained sources. Comparison omitted.");
        }
    }
    if (bounded.dump().size() > 60000) {
        for (const auto * name : {"current", "previous"}) if (bounded[name].is_object()) {
            const auto ref = bounded[name]["receipt_ref"];
            bounded[name] = {{"receipt_ref", ref}, {"coverage_gaps", json::array({"Expanded receipt metadata exceeded the response budget; read the retained receipt directly."})}};
        }
    }
    return common_adapter_success_json(bounded);
}
