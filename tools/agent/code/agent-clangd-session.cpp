#include "agent-clangd-session.h"

#include <sheredom/subprocess.h>

#include <cstdio>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <exception>
#include <condition_variable>
#include <fstream>
#include <map>
#include <thread>
#include <utility>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
std::vector<char *> argv_for(const std::vector<std::string> & values) {
    std::vector<char *> result;
    for (const auto & value : values) result.push_back(const_cast<char *>(value.c_str()));
    result.push_back(nullptr);
    return result;
}
}

struct agent_clangd_session::impl {
    subprocess_s process{};
    FILE * input = nullptr;
    FILE * output = nullptr;
    FILE * diagnostics = nullptr;
    std::mutex write_mutex;
    std::mutex read_mutex;
    std::condition_variable ready;
    std::thread reader;
    std::thread stderr_reader;
    bool stopping = false;
    bool reader_closed = false;
    int64_t pending_id = 0;
    bool response_ready = false;
    agent_clangd_json response;
    std::string read_error;
    std::string stderr_tail;
    uint64_t stderr_bytes = 0;
    bool running = false;
    bool initialized = false;
    bool joined = false;
    int exit_code = 1;
    int64_t next_id = 1;
    agent_clangd_message_decoder decoder;
    struct document { int64_t version; std::string text; };
    std::map<std::string, document> open_documents;
    std::map<std::string, bool> progress_tokens;
};

agent_clangd_session::agent_clangd_session(agent_clangd_session_config config)
    : config_(std::move(config)), state_(std::make_unique<impl>()) {}

agent_clangd_session::~agent_clangd_session() { shutdown(); }

agent_clangd_json agent_clangd_session::status_snapshot() const {
    const int session = session_status_.load();
    const int progress = index_status_.load();
    const auto observed = index_observed_ms_.load();
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::lock_guard<std::mutex> lock(state_->read_mutex);
    return {{"stderr_bytes", state_->stderr_bytes}, {"stderr_tail_bytes", state_->stderr_tail.size()},
        {"reader_running", !state_->reader_closed && session != 0},
        {"session", session == 2 ? "initialized" : session == 1 ? "starting" : "not_running"},
        {"start_on", "semantic_query"},
        {"index_activity", progress == 1 ? "started" : progress == 2 ? "active" : progress == 3 ? "ended" : "unknown"},
        {"observation_age_ms", observed ? agent_clangd_json(now - observed) : agent_clangd_json(nullptr)},
        {"observation_may_be_stale", true}};
}

bool agent_clangd_session::initialized() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_->initialized;
}

bool agent_clangd_session::ensure_started(std::string & error) {
    if (state_->initialized) {
        std::lock_guard<std::mutex> lock(state_->read_mutex);
        if (!state_->reader_closed) return true;
        error = state_->read_error;
        return false;
    }
    if (!state_->running) {
        if (config_.executable.empty()) { error = "clangd executable is empty"; return false; }
        // Keep clangd's workspace index enabled: workspace/symbol depends on
        // it, while the location-based queries are opened explicitly below.
        std::vector<std::string> command = {config_.executable, "--offset-encoding=utf-16"};
        if (!config_.compile_commands_dir.empty() && config_.compile_commands_dir != "auto") command.push_back("--compile-commands-dir=" + config_.compile_commands_dir);
        auto argv = argv_for(command);
        if (subprocess_create(argv.data(), subprocess_option_no_window | subprocess_option_enable_async |
                subprocess_option_inherit_environment | subprocess_option_search_user_path,
                &state_->process) != 0) {
            error = "failed to start clangd";
            return false;
        }
        state_->running = true;
        session_status_ = 1;
        state_->joined = false;
        state_->input = subprocess_stdin(&state_->process);
        state_->output = subprocess_stdout(&state_->process);
        state_->diagnostics = subprocess_stderr(&state_->process);
        if (!state_->input || !state_->output || !state_->diagnostics) { error = "failed to acquire clangd pipes"; return false; }
        state_->stopping = false;
        {
            std::lock_guard<std::mutex> lock(state_->read_mutex);
            state_->reader_closed = false;
            state_->read_error.clear();
            state_->stderr_tail.clear();
            state_->stderr_bytes = 0;
        }
#ifdef _WIN32
        _setmode(_fileno(state_->input), _O_BINARY);
        _setmode(_fileno(state_->output), _O_BINARY);
        _setmode(_fileno(state_->diagnostics), _O_BINARY);
#endif
        try {
            state_->stderr_reader = std::thread([this] { read_stderr(); });
            state_->reader = std::thread([this] { read_stdout(); });
        } catch (const std::exception &) {
            error = "failed to start clangd pipe readers";
            shutdown_locked();
            return false;
        }
    }
    agent_clangd_json response;
    const auto root_uri = config_.repository_root.empty() ? agent_clangd_json(nullptr) : agent_clangd_json(agent_clangd_file_uri(std::filesystem::absolute(config_.repository_root)));
    const auto params = agent_clangd_json{{"processId", nullptr}, {"rootUri", root_uri},
        {"capabilities", {{"textDocument", {{"documentSymbol", {{"hierarchicalDocumentSymbolSupport", true}}}}}, {"window", {{"workDoneProgress", true}}},
            {"workspace", {{"didChangeWatchedFiles", {{"dynamicRegistration", false}}}}}}},
        {"workspaceFolders", agent_clangd_json::array()}};
    if (!send_request("initialize", params, response, error)) return false;
    if (!response.contains("result")) { error = "clangd initialize response did not contain result"; return false; }
    if (!send_notification("initialized", agent_clangd_json::object(), error)) return false;
    state_->initialized = true;
    session_status_ = 2;
    return true;
}

bool agent_clangd_session::write_message(const agent_clangd_json & message, std::string & error) {
    std::string framed;
    try { framed = agent_clangd_encode_message(message); }
    catch (const std::exception &) { error = "clangd message contains invalid UTF-8 or JSON data"; return false; }
    std::lock_guard<std::mutex> lock(state_->write_mutex);
    if (state_->stopping || !state_->input ||
            std::fwrite(framed.data(), 1, framed.size(), state_->input) != framed.size() || std::fflush(state_->input) != 0) {
        error = "failed to write clangd message";
        return false;
    }
    return true;
}

bool agent_clangd_session::send_notification(const std::string & method, const agent_clangd_json & params, std::string & error) {
    return write_message(agent_clangd_notification(method, params), error);
}

bool agent_clangd_session::read_message(agent_clangd_json & message, std::string & error) {
    for (;;) {
        if (state_->decoder.pop(message)) return true;
        const int value = std::fgetc(state_->output);
        if (value == EOF) { error = "clangd closed its output"; return false; }
        const char byte = static_cast<char>(value);
        if (!state_->decoder.feed(&byte, 1, error)) return false;
    }
}

void agent_clangd_session::read_stderr() {
    char buffer[4096];
    for (;;) {
        const auto count = std::fread(buffer, 1, sizeof(buffer), state_->diagnostics);
        if (!count) return;
        std::lock_guard<std::mutex> lock(state_->read_mutex);
        state_->stderr_bytes += count;
        state_->stderr_tail.append(buffer, count);
        if (state_->stderr_tail.size() > 8192) state_->stderr_tail.erase(0, state_->stderr_tail.size() - 8192);
    }
}

void agent_clangd_session::handle_progress(const agent_clangd_json & params) {
    if (!params.is_object() || !params.contains("token") || !params.contains("value") || !params["value"].is_object()) return;
    const auto & token_value = params["token"];
    if (!token_value.is_number_integer() && (!token_value.is_string() || token_value.get_ref<const std::string &>().size() > 256)) return;
    const auto token = token_value.dump();
    const auto & value = params["value"];
    const auto kind = value.value("kind", std::string{});
    if (kind == "begin") {
        if (state_->progress_tokens.size() >= 64 && !state_->progress_tokens.count(token)) return;
        auto title = value.value("title", std::string{});
        std::transform(title.begin(), title.end(), title.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        state_->progress_tokens[token] = title.find("index") != std::string::npos;
    }
    const auto found = state_->progress_tokens.find(token);
    if (found != state_->progress_tokens.end() && found->second && (kind == "begin" || kind == "report" || kind == "end")) {
        const bool other_active = std::any_of(state_->progress_tokens.begin(), state_->progress_tokens.end(),
            [&](const auto & entry) { return entry.first != token && entry.second; });
        index_status_ = kind == "end" ? (other_active ? 2 : 3) : kind == "begin" ? 1 : 2;
        index_observed_ms_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }
    if (kind == "end") state_->progress_tokens.erase(token);
}

void agent_clangd_session::read_stdout() {
    std::string error;
    try {
        for (;;) {
            agent_clangd_json message;
            if (!read_message(message, error)) break;
            if (!message.is_object()) continue;
            if (message.contains("method")) {
                const auto method = message.value("method", std::string{});
                if (message.contains("id")) {
                    agent_clangd_json reply = {{"jsonrpc", "2.0"}, {"id", message["id"]}};
                    if (method == "window/workDoneProgress/create") reply["result"] = nullptr;
                    else reply["error"] = {{"code", -32601}, {"message", "Unsupported clangd server request"}};
                    if (!write_message(reply, error)) break;
                } else if (method == "$/progress") handle_progress(message.value("params", agent_clangd_json::object()));
                continue;
            }
            // Public requests are serialized. Retain only the one expected reply.
            std::lock_guard<std::mutex> lock(state_->read_mutex);
            if (state_->pending_id && message.contains("id") && message["id"] == state_->pending_id && !state_->response_ready) {
                state_->response = std::move(message);
                state_->response_ready = true;
                state_->ready.notify_one();
            }
        }
    } catch (const std::exception &) { error = "clangd response could not be decoded"; }
    {
        std::lock_guard<std::mutex> lock(state_->read_mutex);
        state_->reader_closed = true;
        state_->read_error = error.empty() ? "clangd reader stopped" : error;
    }
    state_->ready.notify_one();
}

bool agent_clangd_session::send_request(const std::string & method, const agent_clangd_json & params, agent_clangd_json & response, std::string & error) {
    const auto id = state_->next_id++;
    {
        std::lock_guard<std::mutex> lock(state_->read_mutex);
        state_->pending_id = id;
        state_->response_ready = false;
        state_->response = nullptr;
    }
    if (!write_message(agent_clangd_request(id, method, params), error)) {
        std::lock_guard<std::mutex> lock(state_->read_mutex);
        state_->pending_id = 0;
        return false;
    }
    std::unique_lock<std::mutex> lock(state_->read_mutex);
    const auto done = [&] { return state_->response_ready || state_->reader_closed; };
    bool ready = true;
    if (!config_.request_timeout_ms) state_->ready.wait(lock, done);
    else ready = state_->ready.wait_for(lock, std::chrono::milliseconds(config_.request_timeout_ms), done);
    state_->pending_id = 0;
    if (!ready) { error = "clangd request timed out"; return false; }
    if (!state_->response_ready) { error = state_->read_error; return false; }
    response = std::move(state_->response);
    state_->response_ready = false;
    if (response.contains("error")) { error = "clangd returned a JSON-RPC error"; return false; }
    error.clear();
    return true;
}

bool agent_clangd_session::request(const std::string & method, const agent_clangd_json & params, agent_clangd_json & response, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ensure_started(error) && send_request(method, params, response, error)) return true;
    state_->initialized = false;
    session_status_ = 0;
    index_status_ = 0;
    index_observed_ms_ = 0;
    shutdown_locked();
    return false;
}

bool agent_clangd_session::open_document(const std::string & uri, const std::string & language_id,
        const std::string & text, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (text.size() > 4 * 1024 * 1024) { error = "clangd document exceeds the 4 MiB limit"; return false; }
    if (!ensure_started(error)) {
        state_->initialized = false;
        shutdown_locked();
        return false;
    }
    auto found = state_->open_documents.find(uri);
    if (found != state_->open_documents.end()) {
        if (found->second.text == text) return true;
        const int64_t version = found->second.version + 1;
        if (!send_notification("textDocument/didChange", {
                {"textDocument", {{"uri", uri}, {"version", version}}},
                {"contentChanges", agent_clangd_json::array({{{"text", text}}})}}, error)) {
            state_->initialized = false; shutdown_locked(); return false;
        }
        found->second = {version, text};
        return true;
    }
    if (state_->open_documents.size() >= 8) {
        const auto evicted = state_->open_documents.begin();
        if (!send_notification("textDocument/didClose", {{"textDocument", {{"uri", evicted->first}}}}, error)) {
            state_->initialized = false; shutdown_locked(); return false;
        }
        state_->open_documents.erase(evicted);
    }
    if (!send_notification("textDocument/didOpen", {
            {"textDocument", {{"uri", uri}, {"languageId", language_id}, {"version", 1}, {"text", text}}}
        }, error)) { state_->initialized = false; shutdown_locked(); return false; }
    state_->open_documents.emplace(uri, impl::document{1, text});
    return true;
}

bool agent_clangd_session::apply_file_changes(const std::vector<agent_project_file_change> & changes,
        std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!state_->initialized) return true;
    agent_clangd_json notifications = agent_clangd_json::array();
    for (const auto & change : changes) {
        if (change.kind == agent_project_file_change_kind::rescan_required) {
            shutdown_locked();
            error.clear();
            return true;
        }
        const auto path = std::filesystem::u8path(change.path);
        const auto uri = agent_clangd_file_uri(path);
        if (change.kind == agent_project_file_change_kind::moved) {
            const auto old_uri = agent_clangd_file_uri(std::filesystem::u8path(change.previous_path));
            auto old = state_->open_documents.find(old_uri);
            if (old != state_->open_documents.end()) {
                if (!send_notification("textDocument/didClose", { {"textDocument", {{"uri", old_uri}}} }, error)) return false;
                state_->open_documents.erase(old);
            }
            // Atomic replacement can target an already-open document. Close
            // its old overlay so clangd reads the replacement from disk.
            auto replaced = state_->open_documents.find(uri);
            if (replaced != state_->open_documents.end()) {
                if (!send_notification("textDocument/didClose", {{"textDocument", {{"uri", uri}}}}, error)) return false;
                state_->open_documents.erase(replaced);
            }
            notifications.push_back({{"uri", old_uri}, {"type", 3}});
            notifications.push_back({{"uri", uri}, {"type", 1}});
        } else if (change.kind == agent_project_file_change_kind::removed) {
            auto old = state_->open_documents.find(uri);
            if (old != state_->open_documents.end()) {
                if (!send_notification("textDocument/didClose", {{"textDocument", {{"uri", uri}}}}, error)) return false;
                state_->open_documents.erase(old);
            }
            notifications.push_back({{"uri", uri}, {"type", 3}});
        } else {
            auto opened = state_->open_documents.find(uri);
            if (opened != state_->open_documents.end()) {
                std::error_code ec;
                const auto size = std::filesystem::file_size(path, ec);
                if (!ec && size <= 4 * 1024 * 1024) {
                    std::ifstream input(path, std::ios::binary);
                    if (!input) { error = "changed clangd document could not be opened"; return false; }
                    std::string text(static_cast<size_t>(size) + 1, '\0');
                    input.read(&text[0], static_cast<std::streamsize>(text.size()));
                    text.resize(static_cast<size_t>(input.gcount()));
                    if (input.bad() || text.size() != size) { error = "changed clangd document could not be read consistently"; return false; }
                    if (!input.bad() && text.size() <= 4 * 1024 * 1024 && text != opened->second.text) {
                        const auto version = opened->second.version + 1;
                        if (!send_notification("textDocument/didChange", {
                                {"textDocument", {{"uri", uri}, {"version", version}}},
                                {"contentChanges", agent_clangd_json::array({{{"text", text}}})}}, error)) return false;
                        opened->second = {version, std::move(text)};
                    }
                } else { error = "changed clangd document is unavailable or exceeds the size limit"; return false; }
            }
            const int type = change.kind == agent_project_file_change_kind::created ? 1 : 2;
            notifications.push_back({{"uri", uri}, {"type", type}});
        }
    }
    if (!notifications.empty() && !send_notification("workspace/didChangeWatchedFiles", {{"changes", std::move(notifications)}}, error)) {
        shutdown_locked();
        return false;
    }
    return true;
}

void agent_clangd_session::stop_for_refresh() {
    std::lock_guard<std::mutex> lock(mutex_);
    shutdown_locked();
}

void agent_clangd_session::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    shutdown_locked();
}

void agent_clangd_session::shutdown_locked() {
    session_status_ = 0;
    index_status_ = 0;
    index_observed_ms_ = 0;
    if (!state_ || !state_->running) return;
    if (state_->initialized) {
        agent_clangd_json ignored;
        std::string error;
        const auto timeout = config_.request_timeout_ms;
        config_.request_timeout_ms = config_.shutdown_timeout_ms;
        const bool stopped = send_request("shutdown", agent_clangd_json::object(), ignored, error);
        config_.request_timeout_ms = timeout;
        if (stopped) send_notification("exit", agent_clangd_json::object(), error);
    }
    {
        // Stop replies before subprocess_alive/join can close the borrowed stdin.
        std::lock_guard<std::mutex> lock(state_->write_mutex);
        state_->stopping = true;
        if (!state_->joined && subprocess_alive(&state_->process)) subprocess_terminate(&state_->process);
        state_->input = nullptr;
    }
    if (state_->reader.joinable()) state_->reader.join();
    if (state_->stderr_reader.joinable()) state_->stderr_reader.join();
    if (!state_->joined) {
        subprocess_join(&state_->process, &state_->exit_code);
        state_->joined = true;
    }
    subprocess_destroy(&state_->process);
    state_->output = nullptr;
    state_->diagnostics = nullptr;
    {
        std::lock_guard<std::mutex> lock(state_->read_mutex);
        state_->pending_id = 0;
        state_->response_ready = false;
        state_->response = nullptr;
        state_->reader_closed = true;
    }
    state_->running = false;
    state_->initialized = false;
    state_->open_documents.clear();
    state_->progress_tokens.clear();
    state_->decoder = agent_clangd_message_decoder();
    index_status_ = 0;
    index_observed_ms_ = 0;
}
