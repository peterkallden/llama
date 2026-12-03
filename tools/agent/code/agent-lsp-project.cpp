#include "agent-lsp-project.h"
#include "agent-clangd-database.h"
#include "agent-lsp-projection.h"
#include <algorithm>
#include <fstream>
using json = agent_lsp_json;

agent_lsp_project::agent_lsp_project(agent_lsp_session_config config) : config_(std::move(config)) {
    if (config_.backend != "clangd") {
        config_.compile_commands_dir.clear();
        config_.compile_commands_source.clear();
        config_.compile_commands_destination.clear();
    }
    if (!config_.compile_commands_destination.empty()) {
        auto destination = std::filesystem::path(config_.compile_commands_destination);
        if (destination.extension() == ".json") destination = destination.parent_path();
        config_.compile_commands_dir = destination.string();
    } else if (!config_.compile_commands_dir.empty() && config_.compile_commands_dir != "auto") {
        auto database = std::filesystem::path(config_.compile_commands_dir);
        if (database.extension() == ".json") {
            config_.compile_commands_dir = database.parent_path().string();
        }
    }
}

std::vector<std::string> agent_lsp_project::supported_file_extensions() const {
    if (config_.backend == "rust-analyzer") return {".rs"};
    if (config_.backend == "csharp-ls") return {".cs"};
    const std::vector<std::string> extensions = {
        ".c", ".m", ".mm", ".C", ".H", ".h", ".cc", ".cp", ".cpp", ".cxx", ".c++",
        ".hh", ".hpp", ".hxx", ".h++", ".inc", ".inl", ".ipp", ".tpp", ".def",
        ".ixx", ".cppm", ".ccm", ".cxxm", ".c++m", ".cu", ".cuh", ".hip", ".hiph"};
    return extensions;
}

std::string agent_lsp_project::language_id(const std::filesystem::path & path) const {
    const auto extension = path.extension().string();
    if (config_.backend == "rust-analyzer") return extension == ".rs" ? "rust" : "";
    if (config_.backend == "csharp-ls") return extension == ".cs" ? "csharp" : "";
    if (extension == ".c") return "c";
    if (extension == ".m") return "objective-c";
    if (extension == ".mm") return "objective-cpp";
    const auto & extensions = supported_file_extensions();
    // CUDA/HIP retain the existing C++ LSP identifier; compile commands select dialect flags.
    return std::find(extensions.begin(), extensions.end(), extension) != extensions.end() ? "cpp" : "";
}


agent_project_file_watch_config agent_lsp_project::watch_config() const {
    agent_project_file_watch_config config;
    config.root = config_.repository_root;
    if (config_.backend == "rust-analyzer") { config.file_extensions = {".rs", ".toml"}; config.file_names = {"Cargo.toml", "Cargo.lock", "rust-toolchain.toml"}; }
    if (config_.backend == "csharp-ls") { config.file_extensions = {".cs", ".csproj", ".sln", ".slnx", ".props", ".targets"}; config.file_names = {"global.json", "NuGet.Config"}; }
    if (!config_.compile_commands_source.empty()) config.explicit_files.push_back(agent_clangd_database_path(config_.compile_commands_source).string());
    if (!config_.compile_commands_destination.empty()) config.explicit_files.push_back(agent_clangd_database_path(config_.compile_commands_destination).string());
    else if (!config_.compile_commands_dir.empty() && config_.compile_commands_dir != "auto") {
        auto path = std::filesystem::path(config_.compile_commands_dir);
        if (path.extension() != ".json") path /= "compile_commands.json";
        config.explicit_files.push_back(path.string());
    }
    config.poll_interval = std::chrono::milliseconds(2000);
    return config;
}

bool agent_lsp_project::requires_restart(const agent_project_file_change & change) const {
    const auto filename = std::filesystem::path(change.path).filename().string();
    const auto extension = std::filesystem::path(change.path).extension().string();
    return (config_.backend == "rust-analyzer" && (filename == "Cargo.toml" || filename == "Cargo.lock" || filename == "rust-toolchain.toml")) ||
        (config_.backend == "csharp-ls" && (extension == ".csproj" || extension == ".sln" || extension == ".slnx" || filename == "global.json" || filename == "Directory.Build.props"));
}

bool agent_lsp_project::invalidates_metadata(const agent_project_file_change & change) const {
    if (config_.backend != "clangd") return false;
    const auto filename = std::filesystem::path(change.path).filename().string();
    const auto extension = std::filesystem::path(change.path).extension().string();
    return filename == "CMakeLists.txt" || filename == "Makefile" || filename == "makefile" ||
        filename == "meson.build" || filename == "configure.ac" || extension == ".cmake" || extension == ".mk";
}

bool agent_lsp_project::metadata_changed(const agent_project_file_change & change) const {
    if (config_.backend != "clangd") return false;
    const auto matches = [&](const std::string & configured) {
        if (configured.empty()) return false;
        const auto expected = agent_clangd_database_path(configured);
        return agent_clangd_database_path(change.path) == expected ||
            (!change.previous_path.empty() && agent_clangd_database_path(change.previous_path) == expected);
    };
    return matches(config_.compile_commands_source) || matches(config_.compile_commands_destination);
}

bool agent_lsp_project::update_metadata(bool & changed, std::string & error) const {
    changed = false;
    if (config_.backend != "clangd") { error.clear(); return true; }
    return agent_clangd_synchronize_database(config_.compile_commands_source, config_.compile_commands_destination,
        config_.compile_commands_dir, config_.repository_root, changed, error);
}

bool agent_lsp_project::has_valid_cached_metadata() const {
    if (config_.backend != "clangd") return false;
    const auto directory = config_.compile_commands_dir.empty() || config_.compile_commands_dir == "auto"
        ? config_.repository_root : config_.compile_commands_dir;
    const auto cached = std::filesystem::path(directory) / "compile_commands.json";
    std::error_code ec;
    const auto size = std::filesystem::file_size(cached, ec);
    if (ec || size > 16 * 1024 * 1024) return false;
    std::ifstream input(cached, std::ios::binary);
    if (!input) return false;
    std::string contents((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    return !input.bad() && contents.size() <= 16 * 1024 * 1024 && agent_clangd_valid_database(contents);
}

std::optional<agent_lsp_project::seed> agent_lsp_project::index_seed() const {
    if (config_.backend != "clangd") return std::nullopt;
    std::error_code ec;
    auto directory = config_.compile_commands_dir.empty() || config_.compile_commands_dir == "auto"
        ? std::filesystem::path(config_.repository_root) : std::filesystem::path(config_.compile_commands_dir);
    auto database = std::filesystem::absolute(directory / "compile_commands.json", ec);
    if (ec) return std::nullopt;
    const auto size = std::filesystem::file_size(database, ec);
    if (ec || size > 16 * 1024 * 1024) return std::nullopt;
    std::ifstream input(database, std::ios::binary);
    if (!input) return std::nullopt;
    std::string contents(16 * 1024 * 1024 + 1, '\0');
    input.read(&contents[0], contents.size());
    contents.resize(static_cast<size_t>(input.gcount()));
    if (input.bad() || contents.size() > 16 * 1024 * 1024) return std::nullopt;
    const auto entries = json::parse(contents, nullptr, false);
    if (!entries.is_array()) return std::nullopt;
    for (const auto & entry : entries) {
        if (!entry.is_object() || !entry.contains("directory") || !entry["directory"].is_string() ||
                !entry.contains("file") || !entry["file"].is_string()) continue;
        std::filesystem::path source;
        std::string location_error;
        const auto path = std::filesystem::path(entry["directory"].get<std::string>()) /
            std::filesystem::path(entry["file"].get<std::string>());
        if (!agent_lsp_repository_path(config_.repository_root, path, source, location_error)) continue;
        if (language_id(source).empty()) continue;
        const auto bytes = std::filesystem::file_size(source, ec);
        if (ec || bytes > 4 * 1024 * 1024) { ec.clear(); continue; }
        std::ifstream file(source, std::ios::binary);
        if (!file) continue;
        std::string text(4 * 1024 * 1024 + 1, '\0');
        file.read(&text[0], text.size());
        text.resize(static_cast<size_t>(file.gcount()));
        if (file.bad() || text.size() > 4 * 1024 * 1024) continue;
        return seed{source, language_id(source), std::move(text)};
    }
    return std::nullopt;
}
