#pragma once

#include "resource/resource-contract.h"
#include "agent/sandbox/sandbox-contract.h"
#include "agent/workspace/workspace-manager.h"
#include "hash/hash.h"
#include <filesystem>
#include <fstream>

// Backend artifact:// handles are workspace-local, not durable resources. Seal
// bounded regular files before the execution receipt references their bytes.
// This helper never resolves a model-supplied host path or follows symlinks.
inline void agent_retain_execution_artifacts(const common_agent_sandbox_request & execution,
        const common_agent_workspace_context & scope, agent_resource_store & store,
        std::vector<common_runtime_resource_ref> & artifacts, std::vector<std::string> & errors) {
    namespace fs = std::filesystem;
    std::vector<common_runtime_resource_ref> retained;
    size_t bytes = 0, count = 0;
    for (const auto & artifact : artifacts) {
        if (artifact.uri.rfind("artifact://", 0) != 0) { retained.push_back(artifact); continue; }
        try {
            if (++count > 128) throw std::runtime_error("artifact count exceeds 128");
            const fs::path name(artifact.name);
            if (artifact.name.empty() || name.is_absolute() || name.lexically_normal() != name ||
                    artifact.name.find('\\') != std::string::npos || artifact.name.find('\0') != std::string::npos)
                throw std::runtime_error("invalid relative artifact name");
            auto path = fs::path(execution.workspace.artifact_path);
            if (path.empty() || fs::is_symlink(fs::symlink_status(path))) throw std::runtime_error("artifact workspace unavailable or symlinked");
            for (const auto & part : name) {
                if (part == ".." || part == ".") throw std::runtime_error("artifact traversal denied");
                path /= part;
                if (fs::is_symlink(fs::symlink_status(path))) throw std::runtime_error("artifact symlink denied");
            }
            if (!fs::is_regular_file(path)) throw std::runtime_error("artifact is not a regular file");
            const auto size = fs::file_size(path);
            if (size > execution.artifacts.max_bytes || bytes > execution.artifacts.max_bytes - size)
                throw std::runtime_error("artifact byte budget exceeded");
            std::ifstream file(path, std::ios::binary);
            std::string contents(static_cast<size_t>(size), '\0');
            if (!file.read(contents.data(), contents.size()) || file.peek() != std::char_traits<char>::eof())
                throw std::runtime_error("artifact changed or could not be read");
            agent_resource_put_request request;
            request.name = artifact.name; request.mime_type = artifact.mime_type.empty() ? "application/octet-stream" : artifact.mime_type;
            if (name.extension() == ".log") request.mime_type = "text/plain";
            if (name.extension() == ".json" || name.extension() == ".sarif") request.mime_type = "application/json";
            if (artifact.name.size() >= 11 && artifact.name.substr(artifact.name.size() - 11) == ".crash.json")
                request.mime_type = "application/vnd.llama-agent.native-crash-bundle+json";
            request.bytes = std::move(contents); request.bytes_are_authoritative = true;
            request.scope = scope.project_id.empty() ? common_runtime_resource_scope::session : common_runtime_resource_scope::project;
            request.namespace_id = scope.namespace_id; request.session_id = scope.session_id;
            request.project_id = scope.project_id; request.turn_id = scope.turn_id;
            const bool skill=execution.result_schema=="skill-script.v1";
            request.source_provider = "native"; request.source_tool = skill ? "skill.script.run" : "development.build-test";
            request.metadata.purpose = skill ? "skill_script_execution_artifact" : "development_execution_artifact";
            request.metadata.content_hash = "sha256:" + hash_sha256_hex(request.bytes.data(), request.bytes.size());
            request.lineage.derivation = skill ? "skill-script-execution-artifact:v1" : "development-execution-artifact:v1";
            request.lineage.parent_uri = execution.workspace.source_snapshot_uri;
            agent_resource_descriptor descriptor; std::string error;
            if (!store.put_bytes(request, descriptor, error)) throw std::runtime_error(error);
            bytes += size; retained.push_back(descriptor);
        } catch (const std::exception & error) { errors.push_back(artifact.name + ": " + error.what()); }
    }
    artifacts = std::move(retained);
}
