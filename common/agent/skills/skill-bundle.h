#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// Keep wire extensions and key order so existing immutable revisions round-trip exactly.
struct common_agent_skill_file {
    std::string path;
    std::string sha256;
    std::string content_base64;
    nlohmann::ordered_json wire = nlohmann::ordered_json::object();
};
struct common_agent_skill_bundle {
    std::string id;
    nlohmann::ordered_json metadata = nlohmann::ordered_json::object();
    std::vector<common_agent_skill_file> files;
    nlohmann::ordered_json wire = nlohmann::ordered_json::object();
};
inline void from_json(const nlohmann::ordered_json & value, common_agent_skill_file & file) {
    file.path=value.at("path").get<std::string>();
    file.sha256=value.at("sha256").get<std::string>();
    file.content_base64=value.at("content_base64").get<std::string>();
    file.wire=value;
    for (const auto * key : {"path", "sha256", "content_base64"}) file.wire[key]=nullptr;
}
inline void to_json(nlohmann::ordered_json & value, const common_agent_skill_file & file) {
    value=file.wire;
    value["path"]=file.path;
    value["sha256"]=file.sha256;
    value["content_base64"]=file.content_base64;
}
inline void from_json(const nlohmann::ordered_json & value, common_agent_skill_bundle & bundle) {
    bundle.id=value.at("id").get<std::string>();
    bundle.metadata=value.at("metadata");
    bundle.files=value.at("files").get<std::vector<common_agent_skill_file>>();
    bundle.wire=value;
    for (const auto * key : {"id", "metadata", "files"}) bundle.wire[key]=nullptr;
}
inline void to_json(nlohmann::ordered_json & value, const common_agent_skill_bundle & bundle) {
    value=bundle.wire;
    value["id"]=bundle.id;
    value["metadata"]=bundle.metadata;
    value["files"]=bundle.files;
}
