#pragma once
// Server-specific project preparation, watched inputs and bounded index seeds.
// This adapter performs no LSP requests and grants no filesystem authority: its
// root/manifests must already be authorized by the host. Session lifecycle and
// synchronization remain owned by the shared provider.
#include "agent-lsp-session.h"
#include <optional>
#include <filesystem>

class agent_lsp_project {
public:
    explicit agent_lsp_project(agent_lsp_session_config config);
    const agent_lsp_session_config & config() const { return config_; }
    std::string language_id(const std::filesystem::path & path) const;
    std::vector<std::string> supported_file_extensions() const;
    agent_project_file_watch_config watch_config() const;
    bool requires_restart(const agent_project_file_change & change) const;
    bool invalidates_metadata(const agent_project_file_change & change) const;
    bool metadata_changed(const agent_project_file_change & change) const;
    bool update_metadata(bool & changed, std::string & error) const;
    bool has_valid_cached_metadata() const;
    struct seed { std::filesystem::path path; std::string language; std::string text; };
    std::optional<seed> index_seed() const;
private:
    agent_lsp_session_config config_;
};
