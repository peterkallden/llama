#pragma once
#include <nlohmann/json.hpp>
#include <string>

// Extend the shared execution receipt without changing its wire representation.
inline std::string common_agent_skill_script_result_schema(const char * execution_result) {
    auto skill_script_result=nlohmann::ordered_json::parse(execution_result);
    skill_script_result["properties"]["status"]["enum"].push_back("input_required");
    skill_script_result["properties"]["review_fingerprint"]={{"type","string"}};
    for(const auto * field:{"artifacts","output_resources"}) {
        skill_script_result["properties"][field]["items"]={{"type","object"},{"properties",{
            {"uri",{{"type","string"},{"x-agent-type","resource_ref"}}},
            {"name",{{"type","string"}}},{"mime_type",{{"type","string"}}},
            {"size_bytes",{{"type","integer"}}},{"sha256",{{"type","string"}}},
            {"content_hash",{{"type","string"}}}}}};
    }
    return skill_script_result.dump();
}

inline constexpr const char * common_agent_skill_files_result_schema = R"({"type":"object","required":["skill_version","files","script_profiles","page"],"properties":{"skill_version":{"type":"string"},"files":{"type":"array","items":{"type":"object","properties":{"path":{"type":"string"},"sha256":{"type":"string"},"bytes":{"type":"integer"},"mime_type":{"type":"string"}}}},"script_profiles":{"type":"array","items":{"type":"object","properties":{"id":{"type":"string"},"execution_class":{"type":"string"},"readiness":{"type":"string"}}}},"page":{"type":"object","properties":{"offset":{"type":"integer"},"total":{"type":"integer"},"next_offset":{"type":["integer","null"]}}}}})";

inline constexpr const char * common_agent_skill_file_open_result_schema = R"({"type":"object","required":["skill_version","path","resource_ref"],"properties":{"skill_version":{"type":"string"},"path":{"type":"string"},"resource_ref":{"type":"string","x-agent-type":"resource_ref"},"sha256":{"type":"string"},"size_bytes":{"type":"integer"},"mime_type":{"type":"string"}}})";
