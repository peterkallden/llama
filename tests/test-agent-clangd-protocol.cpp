#include "agent-clangd-protocol.h"
#include "agent-clangd-session.h"
#include "agent-clangd-provider.h"
#include "agent-clangd-projection.h"
#include "agent-code-syntax.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>
#include <utility>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

// Keep Windows CI failures actionable: MSVC's assert abort is surfaced by CTest
// as STATUS_STACK_BUFFER_OVERRUN, which otherwise hides the failed expression.
#undef assert
#define assert(...) do { \
    if (!(__VA_ARGS__)) { \
        std::fprintf(stderr, "assertion failed at %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
        std::fflush(stderr); \
        std::abort(); \
    } \
} while (false)

static void test_environment(const char * name, const char * value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1); else unsetenv(name);
#endif
}

static int fake_clangd() {
#ifdef _WIN32
    // LSP framing is byte-oriented. The CRT's default text mode rewrites
    // CRLF on stdin/stdout and corrupts Content-Length framed messages.
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    if (std::getenv("LLAMA_TEST_CLANGD_FLOOD")) {
        const std::string log(262144, 'X');
        std::fwrite(log.data(), 1, log.size(), stderr);
        std::fflush(stderr);
    }
    agent_clangd_message_decoder decoder;
    std::string error;
    agent_clangd_json message;
    bool hierarchical = false;
    auto send = [](const agent_clangd_json & value) {
        const auto encoded = agent_clangd_encode_message(value);
        std::fwrite(encoded.data(), 1, encoded.size(), stdout);
        std::fflush(stdout);
    };
    for (;;) {
        if (!decoder.pop(message)) {
            const int byte = std::getchar();
            if (byte == EOF) return 0;
            if (!decoder.feed(std::string(1, static_cast<char>(byte)), error)) return 1;
            continue;
        }
        if (!message.contains("method")) {
            if (const char * replies = std::getenv("LLAMA_TEST_LSP_REPLIES")) {
                std::ofstream output(replies, std::ios::app); output << message.dump() << '\n';
            }
            if (std::getenv("LLAMA_TEST_CLANGD_IDLE") && message.value("id", 0) == 999)
                send(agent_clangd_notification("$/progress", {{"token", "idle-index"}, {"value", {{"kind", "end"}}}}));
            continue;
        }
        const auto method = message["method"].get<std::string>();
        if (const char * log_path = std::getenv("LLAMA_TEST_CLANGD_LOG")) {
            std::ofstream log(log_path, std::ios::app);
            log << message.dump() << '\n';
        }
        if (std::getenv("LLAMA_TEST_CLANGD_CONTEXT") && method == "textDocument/declaration") {
            auto uri = message["params"]["textDocument"]["uri"].get<std::string>();
            if (uri.find("unsupported.cpp") != std::string::npos) {
                send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"error", {{"code", -32601}, {"message", "unsupported"}}}}); continue;
            }
            const bool single = uri.find("single.cpp") != std::string::npos;
            const bool none = uri.find("none.cpp") != std::string::npos;
            uri.replace(uri.find_last_of('/') + 1, std::string::npos, "fixture.h");
            const auto position = agent_clangd_json{{"start", {{"line", 1}, {"character", 4}}}, {"end", {{"line", 1}, {"character", 11}}}};
            if (single || none) {
                const auto result = none ? agent_clangd_json(nullptr) : agent_clangd_json{{"uri", uri}, {"range", position}};
                send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", result}}); continue;
            }
            send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", agent_clangd_json::array({
                {{"targetUri", uri}, {"targetRange", position}, {"targetSelectionRange", position}},
                {{"uri", "file:///outside/forbidden.h"}, {"range", position}}})}});
            continue;
        }
        if (std::getenv("LLAMA_TEST_CLANGD_CONTEXT") && (method == "textDocument/documentSymbol" || method == "textDocument/references")) {
            using json = agent_clangd_json;
            const auto range = [](int first, int column, int last, int end_column) {
                return json{{"start", {{"line", first}, {"character", column}}}, {"end", {{"line", last}, {"character", end_column}}}};
            };
            const auto function = json{{"name", "fixture"}, {"kind", 12}, {"detail", "int ()"},
                {"range", range(1, 0, 4, 0)}, {"selectionRange", range(1, 4, 1, 11)}};
            const auto symbols = json::array({{{"name", "demo"}, {"kind", 3}, {"range", range(0, 0, 5, 0)},
                {"selectionRange", range(0, 10, 0, 14)}, {"children", json::array({function})}}});
            const auto flat = json::array({{{"name", "fixture"}, {"kind", 12}, {"containerName", "demo"},
                {"location", {{"uri", message["params"]["textDocument"]["uri"]}, {"range", range(1, 0, 4, 0)}}}}});
            const auto result = method == "textDocument/documentSymbol" ? (hierarchical ? symbols : flat) : json::array({{
                {"uri", message["params"]["textDocument"]["uri"]}, {"range", range(2, 8, 2, 15)}}});
            send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", result}});
            continue;
        }
        if (method == "initialize") {
            hierarchical = message["params"]["capabilities"].value("textDocument", agent_clangd_json::object()).value("documentSymbol", agent_clangd_json::object()).value("hierarchicalDocumentSymbolSupport", false);
            if (std::getenv("LLAMA_TEST_CLANGD_CONTEXT") && !hierarchical) return 2;
            auto caps = agent_clangd_json::object();
            if (std::getenv("LLAMA_TEST_LSP_GENERIC")) {
                caps = {{"workspaceSymbolProvider", true}, {"documentSymbolProvider", true}, {"referencesProvider", true},
                    {"textDocumentSync", {{"openClose", true}, {"change", 2}}}, {"positionEncoding", "utf-16"}};
                if (std::getenv("LLAMA_TEST_LSP_BAD_ENCODING")) caps["positionEncoding"] = "utf-8";
            }
            if (std::getenv("LLAMA_TEST_LSP_GENERIC")) {
                send({{"jsonrpc", "2.0"}, {"id", 701}, {"method", "workspace/configuration"}, {"params", {{"items", agent_clangd_json::array({{{"section", "sample.setting"}}})}}}});
                send({{"jsonrpc", "2.0"}, {"id", 702}, {"method", "workspace/workspaceFolders"}, {"params", agent_clangd_json::object()}});
                send({{"jsonrpc", "2.0"}, {"id", 703}, {"method", "workspace/applyEdit"}, {"params", {{"edit", agent_clangd_json::object()}}}});
            }
            send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", {{"capabilities", caps}}}});
            if (std::getenv("LLAMA_TEST_CLANGD_IDLE")) {
                send({{"jsonrpc", "2.0"}, {"id", 999}, {"method", "window/workDoneProgress/create"}, {"params", {{"token", "idle-index"}}}});
                send(agent_clangd_notification("$/progress", {{"token", "idle-index"}, {"value", {{"kind", "begin"}, {"title", "Background Index"}}}}));
            }
        } else if (method == "workspace/symbol") {
            send({{"jsonrpc", "2.0"}, {"id", 999}, {"method", "window/workDoneProgress/create"}, {"params", {{"token", "index"}}}});
            send(agent_clangd_notification("$/progress", {{"token", "index"}, {"value", {{"kind", "begin"}, {"title", "Background Index"}}}}));
            send(agent_clangd_notification("$/progress", {{"token", "second-index"}, {"value", {{"kind", "begin"}, {"title", "Background Index"}}}}));
            send(agent_clangd_notification("$/progress", {{"token", "index"}, {"value", {{"kind", "end"}}}}));
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            send(agent_clangd_notification("$/progress", {{"token", "second-index"}, {"value", {{"kind", "end"}}}}));
            send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", agent_clangd_json::array()}});
        } else if (method == "textDocument/references" || method == "textDocument/prepareCallHierarchy" ||
                method == "textDocument/documentSymbol") {
            if (std::getenv("LLAMA_TEST_CLANGD_TIMEOUT")) continue;
            if (std::getenv("LLAMA_TEST_CLANGD_EOF")) return 0;
            if (std::getenv("LLAMA_TEST_CLANGD_MALFORMED")) {
                std::fputs("Content-Length: 9\r\n\r\nnot-json!", stdout); std::fflush(stdout); continue;
            }
            for (int i = 0; i < 128; ++i) send({{"jsonrpc", "2.0"}, {"id", 10000 + i}, {"result", nullptr}});
            send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", agent_clangd_json::array()}});
        }
        else if (method == "shutdown") send({{"jsonrpc", "2.0"}, {"id", message["id"]}, {"result", nullptr}});
        else if (method == "exit") return 0;
    }
}

int main(int argc, char ** argv) try {
    if (argc > 1 && (std::string(argv[1]) == "--offset-encoding=utf-16" || std::string(argv[1]) == "--fake-lsp")) return fake_clangd();
    const auto request = agent_clangd_request(7, "textDocument/definition", {{"textDocument", {{"uri", "file:///workspace/main.cpp"}}}});
    const auto encoded = agent_clangd_encode_message(request);
    agent_clangd_message_decoder decoder;
    std::string error;
    assert(decoder.feed(encoded.substr(0, 11), error));
    assert(decoder.feed(encoded.substr(11), error));
    agent_clangd_json decoded;
    assert(decoder.pop(decoded));
    assert(decoded["id"] == 7 && decoded["method"] == "textDocument/definition");

    const auto notification = agent_clangd_encode_message(agent_clangd_notification("initialized"));
    assert(decoder.feed(notification + encoded, error));
    assert(decoder.pop(decoded) && decoded["method"] == "initialized" && !decoded.contains("id"));
    assert(decoder.pop(decoded) && decoded["id"] == 7);

    agent_clangd_message_decoder limited(8);
    assert(!limited.feed(agent_clangd_encode_message({{"jsonrpc", "2.0"}, {"result", "too long"}}), error));

    agent_clangd_session unavailable({"__llama_missing_clangd__", "", "", 100, 100, "", "", {}});
    assert(unavailable.status_snapshot()["session"] == "not_running");
    assert(unavailable.status_snapshot()["start_on"] == "semantic_query");
    assert(!unavailable.request("workspace/symbol", {{"query", "needle"}}, decoded, error));
    assert(unavailable.status_snapshot()["index_activity"] == "unknown");

    {
        agent_clangd_session fake({std::filesystem::absolute(argv[0]).string(), "", "", 5000, 1000, "", "", {}});
        assert(fake.status_snapshot()["index_activity"] == "unknown");
        bool success = false;
        std::thread worker([&] { agent_clangd_json reply; std::string failure; success = fake.request("workspace/symbol", {{"query", "test"}}, reply, failure); });
        bool observed = false;
        // The test executable also serves as clangd and starts under the same
        // sanitizer instrumentation. Allow process startup before asserting on
        // the progress notification rather than assuming it fits in 500 ms.
        for (int i = 0; i < 1000; ++i) {
            if (fake.status_snapshot()["index_activity"] == "active") { observed = true; break; }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        assert(observed);
        const auto during = fake.status_snapshot();
        assert(during["session"] == "initialized" && during["observation_may_be_stale"] == true);
        worker.join();
        assert(success && fake.status_snapshot()["index_activity"] == "ended");
    }

    {
        test_environment("LLAMA_TEST_CLANGD_FLOOD", "1");
        test_environment("LLAMA_TEST_CLANGD_IDLE", "1");
        agent_clangd_session fake({std::filesystem::absolute(argv[0]).string(), "", "", 5000, 1000, "", "", {}});
        assert(fake.open_document("file:///idle.cpp", "cpp", "int idle;\n", error));
        for (int i = 0; i < 1000 && fake.status_snapshot()["index_activity"] != "ended"; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const auto status = fake.status_snapshot();
        assert(status["index_activity"] == "ended" && status["reader_running"] == true);
        assert(status["stderr_bytes"].get<uint64_t>() >= 262144 && status["stderr_tail_bytes"].get<size_t>() <= 8192);
        assert(status.dump().find(std::string(32, 'X')) == std::string::npos);
        test_environment("LLAMA_TEST_CLANGD_FLOOD", nullptr);
        test_environment("LLAMA_TEST_CLANGD_IDLE", nullptr);
        fake.stop_for_refresh();
        assert(fake.status_snapshot()["reader_running"] == false);
        assert(fake.request("textDocument/references", agent_clangd_json::object(), decoded, error));
    }
    for (const char * failure : {"LLAMA_TEST_CLANGD_TIMEOUT", "LLAMA_TEST_CLANGD_EOF", "LLAMA_TEST_CLANGD_MALFORMED"}) {
        test_environment(failure, "1");
        agent_clangd_session fake({std::filesystem::absolute(argv[0]).string(), "", "", 1500, 100, "", "", {}});
        assert(!fake.request("textDocument/references", agent_clangd_json::object(), decoded, error));
        assert(!error.empty() && fake.status_snapshot()["reader_running"] == false);
        test_environment(failure, nullptr);
        assert(fake.request("textDocument/references", agent_clangd_json::object(), decoded, error));
    }

    {
        const auto root = std::filesystem::temp_directory_path() /
            ("llama-clangd-sync-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
        const auto file = root / "main.cpp";
        const auto log_path = root / "lsp.log";
        { std::ofstream output(file, std::ios::binary); output << "int old_value;\n"; }
#ifdef _WIN32
        _putenv_s("LLAMA_TEST_CLANGD_LOG", log_path.string().c_str());
#else
        setenv("LLAMA_TEST_CLANGD_LOG", log_path.string().c_str(), 1);
#endif
        {
            agent_clangd_session fake({std::filesystem::absolute(argv[0]).string(), root.string(), "", 5000, 1000, "", "", {}});
            const auto uri = agent_clangd_file_uri(file);
            assert(fake.open_document(uri, "cpp", "int old_value;\n", error));
            { std::ofstream output(file, std::ios::binary); output << "int new_value;\n"; }
            assert(fake.apply_file_changes({{agent_project_file_change_kind::changed, file.string(), {}, 1}}, error));
            std::filesystem::remove(file);
            assert(fake.apply_file_changes({{agent_project_file_change_kind::removed, file.string(), {}, 2}}, error));
            fake.stop_for_refresh();
        }
#ifdef _WIN32
        _putenv_s("LLAMA_TEST_CLANGD_LOG", "");
#else
        unsetenv("LLAMA_TEST_CLANGD_LOG");
#endif
        std::ifstream input(log_path);
        const std::string lsp_log((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        assert(lsp_log.find("textDocument/didOpen") != std::string::npos);
        assert(lsp_log.find("textDocument/didChange") != std::string::npos);
        assert(lsp_log.find("workspace/didChangeWatchedFiles") != std::string::npos);
        assert(lsp_log.find("textDocument/didClose") != std::string::npos);
        bool saw_versioned_change = false, saw_delete_notification = false;
        std::istringstream messages(lsp_log);
        std::string line;
        while (std::getline(messages, line)) {
            const auto message = agent_clangd_json::parse(line, nullptr, false);
            assert(message.is_object());
            if (message.value("method", std::string()) == "textDocument/didChange") {
                const auto & params = message.at("params");
                assert(params.at("textDocument").at("uri") == agent_clangd_file_uri(file));
                assert(params.at("textDocument").at("version") == 2);
                assert(params.at("contentChanges").at(0).at("text") == "int new_value;\n");
                saw_versioned_change = true;
            }
            if (message.value("method", std::string()) == "workspace/didChangeWatchedFiles") {
                for (const auto & change : message.at("params").at("changes"))
                    if (change.at("uri") == agent_clangd_file_uri(file) && change.at("type") == 3)
                        saw_delete_notification = true;
            }
        }
        assert(saw_versioned_change && saw_delete_notification);
        input.close();
        std::error_code cleanup_error;
        std::filesystem::remove_all(root, cleanup_error);
        assert(!cleanup_error);
    }

    {
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() / ("llama-clangd-context-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        { std::ofstream file(root / "source.cpp"); file << "namespace demo {\nint fixture() {\n return fixture();\n}\n}\n"; }
        { std::ofstream file(root / "fixture.h"); file << "// Function documentation.\nint fixture();\n"; }
        for (const auto * name : {"single.cpp", "none.cpp", "unsupported.cpp"}) {
            std::ofstream file(root / name); file << "namespace demo {\nint fixture() {\n return fixture();\n}\n}\n";
        }
#ifdef _WIN32
        _putenv_s("LLAMA_TEST_CLANGD_CONTEXT", "1");
#else
        setenv("LLAMA_TEST_CLANGD_CONTEXT", "1", 1);
#endif
        {
            agent_clangd_code_provider provider({fs::absolute(argv[0]).string(), root.string(), "", 5000, 1000, "", "", {}});
            { std::ofstream file(root / "source.py"); file << "def fixture():\n    return fixture()\n"; }
            const auto unsupported_symbol = provider.symbol(R"({"symbol":"fixture","path_hint":"source.py"})");
            const auto unsupported_refs = provider.references(R"({"symbol":"fixture","path_hint":"source.py","line":1})");
            const auto unsupported_calls = provider.call_hierarchy(R"({"symbol":"fixture","path_hint":"source.py","line":1})");
            for (const auto & result : {unsupported_symbol, unsupported_refs, unsupported_calls}) {
                assert(!result.ok && result.failure_code == "tool.code.unsupported_language" && !result.retryable);
            }
            const auto capabilities = provider.status_snapshot();
            assert(capabilities["backend"] == "clangd");
            assert(std::find(capabilities["supported_file_extensions"].begin(), capabilities["supported_file_extensions"].end(), ".cpp") != capabilities["supported_file_extensions"].end());
            assert(std::find(capabilities["supported_file_extensions"].begin(), capabilities["supported_file_extensions"].end(), ".py") == capabilities["supported_file_extensions"].end());
            const auto compact = provider.references(R"({"symbol":"fixture","path_hint":"source.cpp","line":2})");
            assert(compact.ok && !agent_clangd_json::parse(compact.output)["results"][0].contains("context"));
            const auto contextual = provider.references(R"({"symbol":"fixture","path_hint":"source.cpp","line":2,"include_context":true})");
            assert(contextual.ok);
            const auto item = agent_clangd_json::parse(contextual.output)["results"][0];
            assert(item["context_status"] == "available" && item["context"]["lines"].size() == 5);
            assert(item["enclosing_function"]["name"] == "fixture" && item["enclosing_function"]["container_name"] == "demo");
            assert(item["enclosing_function_status"] == "found");
            const auto uri = agent_clangd_file_uri(root / "source.cpp");
            const agent_clangd_json flat = agent_clangd_json::array({{{"name", "fixture"}, {"kind", 12}, {"containerName", "demo"},
                {"location", {{"uri", uri}, {"range", {{"start", {{"line", 1}, {"character", 0}}}, {"end", {{"line", 4}, {"character", 0}}}}}}}}});
            const auto projected = agent_clangd_enclosing_function(flat, 2, 8, uri, root.string());
            assert(projected["name"] == "fixture" && projected["position_kind"] == "range_start" && !projected.contains("function_extent"));
            const auto symbols = provider.symbol(R"({"symbol":"fixture","path_hint":"source.cpp"})");
            assert(symbols.ok);
            const auto definition = agent_clangd_json::parse(symbols.output)["definitions"][0];
            assert(definition["container_name"] == "demo" && definition["detail"] == "int ()");
            assert(definition["function_extent"]["start_line"] == 2 && definition["function_extent"]["end_line"] == 5);
            assert(definition["function_extent"]["end_exclusive"] == true && definition["function_extent"]["column_encoding"] == "utf-16");
            assert(!definition.contains("declarations"));
            const auto with_declarations = provider.symbol(R"({"symbol":"fixture","path_hint":"source.cpp","include_declarations":true})");
            assert(with_declarations.ok);
            const auto linked = agent_clangd_json::parse(with_declarations.output)["definitions"][0];
            assert(linked["declarations"].size() == 1 && linked["declarations"][0]["path"] == "fixture.h");
            assert(linked["declaration_status"] == "partial");
            for (const auto & variant : {std::make_pair("single.cpp", "observed"), std::make_pair("none.cpp", "none"), std::make_pair("unsupported.cpp", "unavailable")}) {
                const auto resolved = provider.symbol(agent_clangd_json{{"symbol", "fixture"}, {"path_hint", variant.first}, {"include_declarations", true}}.dump());
                assert(resolved.ok);
                assert(agent_clangd_json::parse(resolved.output)["definitions"][0]["declaration_status"] == variant.second);
            }
        }
#ifdef _WIN32
        _putenv_s("LLAMA_TEST_CLANGD_CONTEXT", "");
#else
        unsetenv("LLAMA_TEST_CLANGD_CONTEXT");
#endif
        fs::remove_all(root);
    }
    {
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() /
            ("llama-clangd-database-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        const auto source_file = root / "source.cpp";
        const auto database = root / "source-db.json";
        const auto cached = root / "cache" / "compile_commands.json";
        { std::ofstream source(source_file); source << "int fixture;\n"; }
        const agent_clangd_json entries = agent_clangd_json::array({{
            {"directory", root.string()}, {"file", source_file.string()}, {"command", "c++ -c source.cpp"}}});
        { std::ofstream output(database); output << entries.dump(); }
        agent_clangd_session_config config{fs::absolute(argv[0]).string(), root.string(), cached.parent_path().string(), 5000, 1000, database.string(), cached.string(), {}};
        {
            agent_clangd_code_provider provider(std::move(config));
            assert(provider.refresh().ok);
            assert(fs::is_regular_file(cached));
            // Both public position forms reach the provider unchanged. A stale
            // line or column must explain the actual problem to MCP clients.
            const auto reference = provider.references(R"({"symbol":"fixture","path_hint":"source.cpp","line":1,"column":5})");
            assert(reference.ok);
            assert(provider.references(R"({"symbol":"fixture","definition_path":"source.cpp","definition_line":1})").ok);
            const auto calls = provider.call_hierarchy(R"({"symbol":"fixture","definition_path":"source.cpp","definition_line":1,"definition_column":5})");
            assert(calls.ok);
            assert(provider.call_hierarchy(R"({"symbol":"fixture","path_hint":"source.cpp","line":1})").ok);
            const auto stale = provider.references(R"({"symbol":"missing","definition_path":"source.cpp","definition_line":1})");
            assert(!stale.ok && stale.safe_summary.find("location may be stale") != std::string::npos);
            const auto column = provider.call_hierarchy(R"({"symbol":"fixture","path_hint":"source.cpp","line":1,"column":6})");
            assert(!column.ok && column.safe_summary.find("UTF-16 column") != std::string::npos);
            const auto no_location = provider.references(R"({"symbol":"fixture"})");
            assert(!no_location.ok && no_location.safe_summary.find("requires a source location") != std::string::npos);
            { std::ofstream output(database); output << "invalid json"; }
            assert(!provider.refresh().ok);
            assert(provider.symbol(R"({"symbol":"fixture"})").ok);
            const auto status = provider.status_snapshot();
            assert(status["compile_commands_may_be_stale"] == true);
            assert(status["compile_commands_sync_error"].is_string());
            std::ifstream copy(cached);
            assert(agent_clangd_json::parse(copy) == entries);
            copy.close();
        }
        std::error_code cleanup_error;
        fs::remove_all(root, cleanup_error);
        assert(!cleanup_error);
    }

    {
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() / ("llama-lsp-generic-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        const auto replies = (root / "replies.jsonl").string();
        test_environment("LLAMA_TEST_LSP_REPLIES", replies.c_str());
        test_environment("LLAMA_TEST_LSP_GENERIC", "1");
        test_environment("LLAMA_TEST_CLANGD_CONTEXT", "1");
        for (const auto & language : std::vector<std::pair<std::string, std::string>>{{"rust-analyzer", ".rs"}, {"csharp-ls", ".cs"}}) {
            { std::ofstream(root / ("fixture" + language.second)) << "namespace demo {\nint fixture() {\n return fixture();\n}\n}\n"; }
            agent_lsp_session_config config{fs::absolute(argv[0]).string(), root.string(), "", 5000, 1000};
            config.workspace_configuration = {{"sample", {{"setting", "configured"}}}};
            config.backend = language.first; config.arguments = {"--fake-lsp"}; config.strict_capabilities = true;
            agent_lsp_code_provider provider(config);
            const auto path = "fixture" + language.second;
            const auto symbols = provider.symbol(agent_clangd_json{{"symbol", "fixture"}, {"path_hint", path}}.dump());
            assert(symbols.ok && agent_clangd_json::parse(symbols.output)["backend"] == language.first);
            const auto references = provider.references(agent_clangd_json{{"symbol", "fixture"}, {"definition_path", path}, {"definition_line", 2}, {"definition_column", 5}}.dump());
            assert(references.ok);
            const auto calls = provider.call_hierarchy(agent_clangd_json{{"symbol", "fixture"}, {"path_hint", path}, {"line", 2}, {"column", 5}}.dump());
            assert(!calls.ok && calls.failure_code == "tool.code.unsupported_feature");
            assert(provider.status_snapshot()["server_capabilities"]["referencesProvider"] == true);
            assert(provider.refresh().ok);
        }
        {
            std::ifstream input(replies); std::string line;
            int configuration = 0, workspace = 0, edits = 0;
            while (std::getline(input, line)) {
                const auto reply = agent_clangd_json::parse(line);
                if (reply.value("id", 0) == 701) { assert(reply["result"][0] == "configured"); ++configuration; }
                if (reply.value("id", 0) == 702) { assert(reply["result"].size() == 1); ++workspace; }
                if (reply.value("id", 0) == 703) { assert(reply["result"]["applied"] == false); ++edits; }
            }
            assert(configuration == 2 && workspace == 2 && edits == 2);
        }
        test_environment("LLAMA_TEST_LSP_REPLIES", nullptr);
        test_environment("LLAMA_TEST_LSP_BAD_ENCODING", "1");
        agent_lsp_session_config config{fs::absolute(argv[0]).string(), root.string(), "", 5000, 1000};
        config.backend = "rust-analyzer"; config.arguments = {"--fake-lsp"}; config.strict_capabilities = true;
        agent_lsp_session bad_encoding(config);
        assert(!bad_encoding.request("workspace/symbol", {{"query", "fixture"}}, decoded, error));
        assert(error.find("position encoding") != std::string::npos);
        test_environment("LLAMA_TEST_LSP_BAD_ENCODING", nullptr);
        test_environment("LLAMA_TEST_LSP_GENERIC", nullptr);
        test_environment("LLAMA_TEST_CLANGD_CONTEXT", nullptr);
        std::error_code cleanup; fs::remove_all(root, cleanup); assert(!cleanup);
    }

    {
        const std::vector<std::pair<std::string, std::string>> sources = {
            {"fixture.cpp", "int fixture(int value) { assert(value > 0); if (value < 0) { return 0; } return value; }\nint other() { assert(false); return 0; }\n"},
            {"fixture.rs", "fn fixture(value: i32) -> i32 { assert!(value > 0); if value < 0 { return 0; } value }\nfn other() { assert!(false); }\n"},
            {"fixture.cs", "class Store { int fixture(int value) { System.Diagnostics.Debug.Assert(value > 0); if (value < 0) { return 0; } return value; } }\n"}};
        for (const auto & source : sources) {
            const auto result = agent_code_syntax(source.first, source.second, "fixture", 1);
            if (result["status"] == "available") {
                assert(result["assertion_candidates"].size() == 1 && result["validation_candidates"].size() == 1);
                assert(result["establishes_invariants"] == false && result["function_extent"]["column_encoding"] == "utf-16");
            } else assert(result.value("reason", std::string{}) == "syntax_support_not_built");
        }
    }

    {
        const std::string overloads = "int fixture(int v) { assert(v > 0); return v; } int fixture(double v) { assert(v < 0); return 0; }";
        const auto first = agent_code_syntax("overloads.cpp", overloads, "fixture", 1, overloads.find("fixture") + 1);
        if (first["status"] == "available") {
            assert(first["assertion_candidates"].size() == 1 && first["assertion_candidates"][0]["text"] == "assert(v > 0)");
            const auto second = agent_code_syntax("overloads.cpp", overloads, "fixture", 1, overloads.rfind("fixture") + 1);
            assert(second["status"] == "available" && second["assertion_candidates"][0]["text"] == "assert(v < 0)");
            const auto ambiguous = agent_code_syntax("overloads.cpp", overloads, "fixture", 1);
            assert(ambiguous["status"] == "unavailable" && ambiguous["reason"] == "ambiguous_function");
        } else assert(first["reason"] == "syntax_support_not_built");
    }

    {
        const std::string source = "int Store::lookup(int v) { if (v < 0) return 0; return v; }\n"
            "auto anonymous = [](int v) { return v; };\n";
        const auto result = agent_code_syntax("qualified.cpp", source, "lookup", 1, 12);
        if (result["status"] == "available") {
            assert(result["validation_candidates"].size() == 1);
            const auto absent = agent_code_syntax("qualified.cpp", source, "missing", 0);
            assert(absent["status"] == "unavailable" && absent["reason"] == "function_not_found");
        } else assert(result["reason"] == "syntax_support_not_built");
    }

    if (std::getenv("LLAMA_AGENT_CLANGD_LIVE_TEST") != nullptr) {
        agent_clangd_session live({"clangd", "", "", 5000, 5000, "", "", {}});
        error.clear();
        if (!live.request("workspace/symbol", {{"query", "common_schema_normalize"}}, decoded, error)) {
            std::fprintf(stderr, "clangd live request failed: %s\n", error.c_str());
            return 2;
        }
    }
    return 0;
} catch (const std::exception & error) {
    std::fprintf(stderr, "clangd protocol test failed: %s\n", error.what());
    return 1;
}
