#pragma once
// csharp-ls --solution requires a solution, not a csproj. Wrap one approved
// project in host cache without editing the source or discovering other projects.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
inline std::string agent_csharp_solution(const std::string & project, const std::filesystem::path & cache) {
    namespace fs = std::filesystem;
    if (fs::path(project).extension() != ".csproj") return project;
    if (project.find_first_of("\r\n\"") != std::string::npos) throw std::runtime_error("C# project path cannot be represented in a solution.");
    const std::string content = "Microsoft Visual Studio Solution File, Format Version 12.00\n"
        "# Visual Studio Version 17\n"
        "Project(\"{FAE04EC0-301F-11D3-BF4B-00C04F79EFBC}\") = \"SelectedProject\", \"" + project +
        "\", \"{7B12A528-A3A7-4F03-8A9F-EA39ACBEAFA1}\"\nEndProject\nGlobal\nEndGlobal\n";
    fs::create_directories(cache);
    const auto target = cache / "selected-project.sln";
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(target, ec))) throw std::runtime_error("C# cached solution must not be a symlink.");
    std::ifstream prior(target, std::ios::binary);
    if (prior) {
        std::string bytes(content.size() + 1, '\0'); prior.read(&bytes[0], static_cast<std::streamsize>(bytes.size()));
        bytes.resize(static_cast<size_t>(prior.gcount()));
        if (!prior.bad() && bytes == content) return target.string();
    }
    auto temporary = target; temporary += ".tmp." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(content.data(), static_cast<std::streamsize>(content.size())); output.close();
        if (!output) { fs::remove(temporary, ec); throw std::runtime_error("C# cached solution could not be written."); }
    }
    fs::rename(temporary, target, ec);
    if (ec) { fs::remove(temporary); throw std::runtime_error("C# cached solution could not be published."); }
    return target.string();
}
