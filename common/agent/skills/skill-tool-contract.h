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

inline constexpr const char * common_agent_skill_files_description = "List files in an imported skill revision. When a method is active, omit skill_version entirely; the host binds its exact revision. Only for unbound access, supply skill_version from the Skill manifest. Follow page.next_offset for additional files.";
inline constexpr const char * common_agent_skill_files_input_schema = R"({"type":"object","additionalProperties":false,"properties":{"skill_version":{"type":"string","maxLength":1024,"description":"Omit when a method is active; the host provides its pinned revision. For unbound access only, copy the exact skill_version from the Skill manifest."},"offset":{"type":"integer","minimum":0},"limit":{"type":"integer","minimum":1,"maximum":32}}})";

inline constexpr const char * common_agent_skill_file_open_description = "Open exact immutable bytes of an imported skill file. Use resource.read on the returned resource_ref. When a method is active, omit skill_version: the host supplies it. Relative paths refer to the skill root; imported files do not grant execution rights.";
inline constexpr const char * common_agent_skill_file_open_input_schema = R"({"type":"object","additionalProperties":false,"required":["path"],"properties":{"skill_version":{"type":"string","maxLength":1024,"description":"Omit when a method is active; the host provides its pinned revision. For unbound access only, copy the exact skill_version from the Skill manifest."},"path":{"type":"string","minLength":1,"maxLength":1024}}})";

inline constexpr const char * common_agent_skill_script_run_description = "Run an imported skill file using a host interpreter profile and sandbox. When a method is active, omit skill_version entirely: the host binds its exact revision. Supply skill_version only for unbound access. Use skill.files to list interpreter profiles. Source is read-only; write output under /workspace/artifacts. resource_refs are staged as __inputs/0, __inputs/1, etc. No shell command or host environment is accepted. Returns a source-bound sandbox receipt. Artifact files are in artifacts; read each artifact using its uri field. output_resources contains stdout and stderr resources, also using uri.";
inline constexpr const char * common_agent_skill_script_run_input_schema = R"({"type":"object","additionalProperties":false,"required":["path","profile"],"properties":{"skill_version":{"type":"string","maxLength":1024,"description":"Omit when a method is active; the host provides its pinned revision. For unbound access only, copy the exact skill_version from the Skill manifest."},"path":{"type":"string","minLength":1,"maxLength":1024},"profile":{"type":"string","minLength":1,"maxLength":64},"arguments":{"type":"array","maxItems":64,"items":{"type":"string","maxLength":4096}},"resource_refs":{"type":"array","maxItems":16,"items":{"type":"string","maxLength":1024,"x-agent-type":"resource_ref"}}}})";
