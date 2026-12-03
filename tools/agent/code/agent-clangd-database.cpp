#include "agent-clangd-database.h"
#include "agent-lsp-protocol.h"
#include <chrono>
#include <fstream>
using json = agent_lsp_json;
bool agent_clangd_valid_database(const std::string & contents) {
    const auto entries = json::parse(contents, nullptr, false);
    if (!entries.is_array() || entries.size() > 100000) return false;
    for (const auto & entry : entries) {
        if (!entry.is_object() || !entry.contains("directory") || !entry["directory"].is_string() ||
                entry["directory"].get_ref<const std::string &>().empty() ||
                entry["directory"].get_ref<const std::string &>().find('\0') != std::string::npos ||
                !entry.contains("file") || !entry["file"].is_string() ||
                entry["file"].get_ref<const std::string &>().empty() ||
                entry["file"].get_ref<const std::string &>().find('\0') != std::string::npos ||
                (!entry.contains("command") && !entry.contains("arguments")) ||
                (entry.contains("command") && (!entry["command"].is_string() ||
                    entry["command"].get_ref<const std::string &>().empty() ||
                    entry["command"].get_ref<const std::string &>().find('\0') != std::string::npos)) ||
                (entry.contains("arguments") && (!entry["arguments"].is_array() || entry["arguments"].empty()))) return false;
        if (entry.contains("arguments")) {
            for (const auto & argument : entry["arguments"])
                if (!argument.is_string() || argument.get_ref<const std::string &>().find('\0') != std::string::npos) return false;
        }
    }
    return true;
}

std::filesystem::path agent_clangd_database_path(const std::string & value) {
    auto path = std::filesystem::path(value);
    if (!value.empty() && path.extension() != ".json") path /= "compile_commands.json";
    std::error_code ec;
    const auto canonical = std::filesystem::weakly_canonical(path, ec);
    return ec ? path.lexically_normal() : canonical;
}

bool agent_clangd_synchronize_database(const std::string & compile_commands_source_,
        const std::string & compile_commands_destination_, const std::string & compile_commands_dir_,
        const std::string & repository_root_, bool & changed, std::string & error) {
    changed = false;
    if (compile_commands_source_.empty()) return true;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path source = fs::absolute(compile_commands_source_, ec);
    if (ec) { error = "configured compilation database source could not be resolved"; return false; }
    if (fs::is_directory(source, ec) && !ec) source /= "compile_commands.json";
    const auto bytes = fs::file_size(source, ec);
    if (ec || bytes > 16 * 1024 * 1024) { error = "configured compilation database source is unavailable or exceeds 16 MiB"; return false; }
    std::ifstream input(source, std::ios::binary);
    if (!input) { error = "configured compilation database source could not be opened"; return false; }
    std::string contents(static_cast<size_t>(bytes), '\0');
    input.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (input.bad() || static_cast<size_t>(input.gcount()) != contents.size()) {
        error = "configured compilation database changed while being read";
        return false;
    }
    if (!agent_clangd_valid_database(contents)) { error = "configured compilation database is invalid or exceeds its entry limit"; return false; }

    fs::path destination = compile_commands_destination_.empty()
        ? fs::path(compile_commands_dir_) : fs::path(compile_commands_destination_);
    if (destination.empty() || destination == "auto") destination = repository_root_;
    destination = fs::absolute(destination, ec);
    if (ec) { error = "configured compilation database destination could not be resolved"; return false; }
    if (destination.extension() != ".json") destination /= "compile_commands.json";
    std::error_code source_canonical_error, destination_canonical_error;
    const auto canonical_source = fs::weakly_canonical(source, source_canonical_error);
    const auto canonical_destination = fs::weakly_canonical(destination, destination_canonical_error);
    if (!source_canonical_error && !destination_canonical_error && canonical_source == canonical_destination) {
        error.clear();
        return true;
    }
    std::ifstream existing(destination, std::ios::binary);
    if (existing) {
        std::string prior((std::istreambuf_iterator<char>(existing)), std::istreambuf_iterator<char>());
        if (prior == contents) { error.clear(); return true; }
    }
    fs::create_directories(destination.parent_path(), ec);
    if (ec) { error = "compilation database destination directory could not be created"; return false; }
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    auto temporary = destination;
    temporary += ".tmp." + std::to_string(suffix);
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        output.flush();
        if (!output) { fs::remove(temporary, ec); error = "temporary compilation database could not be written"; return false; }
    }
    fs::rename(temporary, destination, ec);
    if (ec) {
        fs::remove(temporary, ec);
        error = "validated compilation database could not be published atomically";
        return false;
    }
    changed = true;
    error.clear();
    return true;
}
