#pragma once
// Clangd-specific database validation and atomic cache publication. Other
// language providers do not read or synthesize compilation databases.
#include <filesystem>
#include <string>
bool agent_clangd_valid_database(const std::string & contents);
std::filesystem::path agent_clangd_database_path(const std::string & value);
bool agent_clangd_synchronize_database(const std::string & source, const std::string & destination,
    const std::string & directory, const std::string & repository_root, bool & changed, std::string & error);
