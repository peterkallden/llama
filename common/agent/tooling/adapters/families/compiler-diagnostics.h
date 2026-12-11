#pragma once

#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>
#include <string>

// Normalize bounded compiler evidence. Original input remains in its resource;
// suggestions and secondary spans are evidence, never automatic edits.
inline nlohmann::ordered_json common_compiler_diagnostics(const std::string & input) {
    using json = nlohmann::ordered_json;
    json diagnostics = json::array();
    bool truncated = false;
    auto append = [&](json entry) {
        if (diagnostics.size() < 256) diagnostics.push_back(std::move(entry));
        else truncated = true;
    };
    auto rust = [&](const json & message) {
        if (!message.is_object() || !message.contains("message") || !message["message"].is_string()) return;
        json entry = {{"origin", "rustc"}, {"severity", message.value("level", "unknown")},
            {"message", message["message"]}, {"code", nullptr}, {"locations", json::array()},
            {"related", message.value("children", json::array())}, {"suggestions", json::array()}};
        if (message.contains("code") && message["code"].is_object()) entry["code"] = message["code"].value("code", "");
        if (message.contains("spans") && message["spans"].is_array()) for (const auto & span : message["spans"]) {
            if (!span.is_object()) continue;
            entry["locations"].push_back(span);
            if (span.value("is_primary", false) && span.contains("file_name")) {
                entry["path"] = span["file_name"]; entry["line"] = span.value("line_start", 0);
                entry["column"] = span.value("column_start", 0);
            }
            if (span.contains("suggested_replacement") && span["suggested_replacement"].is_string())
                entry["suggestions"].push_back(span);
        }
        entry["position_encoding"] = "unicode_scalar";
        append(std::move(entry));
    };
    auto document = json::parse(input, nullptr, false);
    if (document.is_object() && document.contains("runs") && document["runs"].is_array()) {
        for (const auto & run : document["runs"]) {
            if (!run.is_object() || !run.contains("results") || !run["results"].is_array()) continue;
            for (const auto & result : run["results"]) {
                if (!result.is_object()) continue;
                const auto message = result.value("message", json::object());
                if (!message.is_object()) continue;
                json entry = {{"origin", "sarif"}, {"severity", result.value("level", "warning")},
                    {"code", result.value("ruleId", "")}, {"message", message.value("text", message.value("markdown", ""))},
                    {"locations", result.value("locations", json::array())},
                    {"related", result.value("relatedLocations", json::array())},
                    {"suggestions", result.value("fixes", json::array())}, {"position_encoding", "producer_defined"}};
                entry["column_kind"]=run.value("columnKind",json(nullptr));
                if(entry["locations"].is_array() && !entry["locations"].empty() && entry["locations"][0].is_object()) {
                    const auto physical=entry["locations"][0].value("physicalLocation",json::object());
                    if(physical.is_object()) {
                        auto artifact=physical.value("artifactLocation",json::object());
                        if(artifact.is_object() && !artifact.contains("uri") && artifact.contains("index") && artifact["index"].is_number_unsigned() && run.contains("artifacts") && run["artifacts"].is_array()) {
                            const auto index=artifact["index"].get<size_t>();
                            if(index<run["artifacts"].size() && run["artifacts"][index].is_object()) artifact=run["artifacts"][index].value("location",json::object());
                        }
                        if(artifact.is_object() && artifact.contains("uri")) entry["path"]=artifact["uri"];
                        const auto region=physical.value("region",json::object());
                        if(region.is_object()) { entry["line"]=region.value("startLine",0);entry["column"]=region.value("startColumn",0); }
                    }
                }
                append(std::move(entry));
            }
        }
    } else {
        const std::regex gcc(R"(^(.+):(\d+):(\d+):\s*(fatal error|error|warning|note):\s*(.*)$)");
        const std::regex msvc(R"(^\s*(.+)\((\d+),(\d+)(?:,\d+,\d+)?\):\s*(error|warning|note)\s*([A-Za-z]+\d+)?\s*:\s*(.*)$)");
        std::istringstream lines(input); std::string line;
        while (std::getline(lines, line)) {
            auto value = json::parse(line, nullptr, false);
            if (value.is_object()) {
                if (value.value("reason", "") == "compiler-message" && value.contains("message") && value["message"].is_object()) rust(value["message"]);
                else if (value.value("$message_type", "") == "diagnostic" || (value.contains("spans") && value.contains("level"))) rust(value);
                continue;
            }
            std::smatch match;
            if (std::regex_match(line, match, gcc)) {
                append({{"origin", "compiler-text"}, {"path", match[1].str()}, {"line", std::stoi(match[2].str())},
                    {"column", std::stoi(match[3].str())}, {"severity", match[4].str()}, {"message", match[5].str()}});
            } else if (std::regex_match(line, match, msvc)) {
                const auto code = match[5].str();
                append({{"origin", code.rfind("CS", 0) == 0 ? "csharp" : "msvc-text"}, {"path", match[1].str()},
                    {"line", std::stoi(match[2].str())}, {"column", std::stoi(match[3].str())},
                    {"severity", match[4].str()}, {"code", code}, {"message", match[6].str()}});
            } else {
                // MSBuild failures do not necessarily have a source span.
                static const std::regex msbuild(R"(^.*\b(error|warning)\s+(MSB\d+)\s*:\s*(.*)$)");
                if (std::regex_match(line, match, msbuild)) append({{"origin", "msbuild"}, {"severity", match[1].str()},
                    {"code", match[2].str()}, {"message", match[3].str()}});
            }
        }
    }
    while(!diagnostics.empty() && diagnostics.dump().size()>58000) { diagnostics.erase(diagnostics.end()-1);truncated=true; }
    return {{"schema", "compiler-diagnostics.v1"}, {"diagnostics", diagnostics}, {"count", diagnostics.size()},
        {"truncated", truncated}, {"complete", false}, {"limitations", json::array({"Unrecognized output remains raw evidence; absent diagnostics do not prove successful compilation."})}};
}
