#include "tools/agent/code/agent-clangd-provider.h"
#include "tools/agent/host/agent-project-source-bindings.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>

namespace {
using json = agent_clangd_json;
void require(bool valid, const std::string & message) { if (!valid) throw std::runtime_error(message); }
void environment(const char * value) {
#ifdef _WIN32
    _putenv_s("LLAMA_CACHE", value ? value : "");
#else
    if (value) setenv("LLAMA_CACHE", value, 1); else unsetenv("LLAMA_CACHE");
#endif
}
}

int run(int argc, char ** argv) {
    if (argc != 2) { std::cout << "clangd unavailable; reference smoke skipped\n"; return 77; }
    namespace fs = std::filesystem;
    const auto root = fs::canonical(fs::temp_directory_path()) / ("llama-clangd-references-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const char * prior = std::getenv("LLAMA_CACHE");
    const bool had_prior = prior != nullptr;
    const std::string saved = prior ? prior : "";
    fs::create_directories(root);
    struct cleanup {
        fs::path root; bool had_prior; std::string saved;
        ~cleanup() { environment(had_prior ? saved.c_str() : nullptr); std::error_code ec; fs::remove_all(root, ec); }
    } cleanup{root, had_prior, saved};
    const auto cache_root = (root / "cache").string();
    environment(cache_root.c_str());
    { std::ofstream(root / "fixture.h") << "int lookup(int);\nint lookup(double);\n"; }
    { std::ofstream(root / "definition.cpp") << "#include \"fixture.h\"\nint lookup(int value) { return value; }\nint lookup(double value) { return int(value); }\n"; }
    { std::ofstream(root / "caller-a.cpp") << "#include \"fixture.h\"\nint first() { return lookup(1); }\n"; }
    { std::ofstream(root / "caller-b.cpp") << "#include \"fixture.h\"\nint second() { return lookup(2); }\nint unrelated() { return lookup(2.0); }\n"; }
    json database = json::array();
    for (const char * name : {"definition.cpp", "caller-a.cpp", "caller-b.cpp"}) database.push_back({
        {"directory", root.string()}, {"file", (root / name).string()},
        {"arguments", json::array({"clang++", "-std=c++17", "-c", (root / name).string()})}});
    const auto source_database = root / "compile_commands.json";
    { std::ofstream(source_database) << database.dump(); }
    common_agent_scope scope; scope.namespace_id = "reference-smoke"; scope.project_id = "isolated";
    const json source = {{"source_id", "fixture"}, {"root", root.string()}};
    const json profile = {{"id", "cpu"}, {"compile_commands", source_database.string()}};
    agent_host_diagnostics_config diagnostics; diagnostics.clangd_executable = argv[1];
    const auto cache = agent_project_source_index_database(scope, source, profile, diagnostics);
    for (int pass = 0; pass < 2; ++pass) {
        require(cache == agent_project_source_index_database(scope, source, profile, diagnostics), "cache identity changed on restart");
        agent_clangd_code_provider provider({argv[1], root.string(), fs::path(cache).parent_path().string(),
            5000, 1000, source_database.string(), cache, {}});
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(25);
        bool found = false;
        size_t count = 0;
        std::string last_response;
        do {
            const auto response = provider.references(R"({"symbol":"lookup","definition_path":"definition.cpp","definition_line":2,"definition_column":5,"max_results":32})");
            require(response.ok, "real clangd reference request failed");
            last_response = response.output;
            const auto result = json::parse(response.output);
            std::set<std::string> paths;
            for (const auto & item : result["results"]) {
                paths.insert(item.at("path").get<std::string>());
                require(item.at("path") != "caller-b.cpp" || item.at("line") != 3, "unrelated overload was included");
            }
            count = result["results"].size();
            found = paths.count("caller-a.cpp") && paths.count("caller-b.cpp");
            if (found) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        } while (std::chrono::steady_clock::now() < deadline);
        require(found, "background index did not return both cross-file callers: " + provider.status_snapshot().dump() + " response=" + last_response);
        const auto status = provider.status_snapshot();
        require(status["reader_running"] == true, "continuous reader stopped: " + status.dump());
        std::cout << "pass=" << pass << " semantic_references=" << count << " both_callers=true overload_isolated=true\n";
    }
    bool shards = false;
    for (const auto & entry : fs::recursive_directory_iterator(fs::path(cache).parent_path()))
        if (entry.is_regular_file() && entry.path().extension() == ".idx") shards = true;
    require(shards, "persistent background index shards missing");
    std::cout << "persistent_index_shards=true\n";
    return 0;
}

int main(int argc, char ** argv) {
    try { return run(argc, argv); }
    catch (const std::exception & error) { std::cerr << error.what() << "\n"; return 1; }
}
