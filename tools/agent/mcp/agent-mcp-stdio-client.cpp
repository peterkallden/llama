#include "agent-mcp-stream.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include "agent-mcp-protocol.h"
#include "agent-mcp-peer.h"
#include "../tooling/agent-tool-provider.h"

#include <sheredom/subprocess.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <mutex>
#include <sstream>
#include <thread>
#include <utility>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using json = nlohmann::ordered_json;

namespace {

std::vector<char *> to_cstr_vec(const std::vector<std::string> & values) {
    std::vector<char *> result;
    result.reserve(values.size() + 1);
    for (const auto & value : values) {
        result.push_back(const_cast<char *>(value.c_str()));
    }
    result.push_back(nullptr);
    return result;
}

bool read_json_rpc_message_from_subprocess(
        subprocess_s & process,
        std::string & buffer,
        json & message,
        std::string & error,
        std::optional<std::chrono::steady_clock::time_point> deadline,
        const std::function<bool()> & alive) {
    for (;;) {
        if (parse_mcp_stdio_message(buffer, message, error)) {
            return error.empty();
        }
        if (deadline.has_value() && std::chrono::steady_clock::now() >= *deadline) {
            error = "MCP request timeout";
            return false;
        }

        char chunk[4096];
        const unsigned count = subprocess_read_stdout(&process, chunk, sizeof(chunk));
        if (count > 0) {
            buffer.append(chunk, count);
            continue;
        }
        if (!alive()) {
            if (buffer.empty()) {
                error = "MCP server closed stdout before a JSON-RPC response";
            } else {
                error = "failed to read complete MCP server response body";
            }
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

void append_tail(std::string & tail, const char * data, size_t size, size_t max_size) {
    if (data == nullptr || size == 0 || max_size == 0) {
        return;
    }

    tail.append(data, size);
    if (tail.size() > max_size) {
        tail.erase(0, tail.size() - max_size);
    }
}

std::optional<std::chrono::steady_clock::time_point> mcp_request_deadline(
        const agent_tool_context & context,
        uint32_t configured_timeout_ms) {
    std::optional<std::chrono::steady_clock::time_point> deadline =
        context.execution_control.deadline;
    if (configured_timeout_ms > 0) {
        const auto configured = std::chrono::steady_clock::now() +
            std::chrono::milliseconds(configured_timeout_ms);
        if (!deadline.has_value() || configured < *deadline) {
            deadline = configured;
        }
    }
    return deadline;
}

} // namespace

struct agent_mcp_stdio_client::impl {
    subprocess_s proc{};
    FILE * in = nullptr;
    FILE * out = nullptr;
    FILE * err = nullptr;
    int next_request_id = 1;
    std::atomic<int> exit_code{1};
    std::atomic<bool> running{false};
    std::atomic<bool> initialized{false};
    bool modern = false;
    bool probed = false;
    json capabilities = json::object();
    std::atomic<bool> joined{false};
    std::string stdout_buffer;
    std::string stderr_tail;
    std::mutex request_mutex;
    mutable std::recursive_mutex process_mutex;
    std::recursive_mutex lifecycle_mutex;
    std::mutex replies_mutex;
    mutable std::mutex stderr_mutex;
    std::condition_variable replies_changed;
    std::atomic<bool> reader_stop{false};
    std::thread reader;
    std::string reader_error;
    struct response_slot { json response; bool ready = false; };
    struct subscription_slot { std::deque<json> messages; size_t bytes = 0; bool overflow = false; };
    std::map<int, std::shared_ptr<response_slot>> pending;
    std::map<int, std::shared_ptr<subscription_slot>> subscriptions;
    static constexpr size_t max_stderr_tail_bytes = 4096;
};

agent_mcp_stdio_client::agent_mcp_stdio_client(agent_mcp_stdio_client_config config)
    : config(std::move(config))
    , state(std::make_unique<impl>()) {}

agent_mcp_stdio_client::~agent_mcp_stdio_client() {
    shutdown_process();
}

bool agent_mcp_stdio_client::ensure_started(
        std::string & error,
        std::optional<std::chrono::steady_clock::time_point> deadline) {
    std::lock_guard<std::recursive_mutex> lifecycle(state->lifecycle_mutex);
    error.clear();
    deadline = effective_deadline(deadline);
    if (state->initialized) {
        return true;
    }

    if (!state->running) {
        // A timed-out request may still be finishing teardown. Never replace
        // its process handles until its writer/teardown boundary is released.
        std::lock_guard<std::mutex> write_lock(state->request_mutex);
        std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
        if (config.command_line.empty()) {
            error = "MCP stdio client requires a server command line";
            return false;
        }

        auto argv = to_cstr_vec(config.command_line);
        const int options =
            subprocess_option_no_window |
            subprocess_option_enable_async |
            subprocess_option_enable_async_no_wait |
            subprocess_option_inherit_environment;

        if (subprocess_create(argv.data(), options, &state->proc) != 0) {
            error = "failed to spawn MCP stdio server process";
            return false;
        }

        state->in = subprocess_stdin(&state->proc);
        state->out = subprocess_stdout(&state->proc);
        state->err = subprocess_stderr(&state->proc);
        if (!state->in || !state->out || !state->err) {
            error = "failed to acquire MCP stdio pipes";
            shutdown_process();
            return false;
        }
#ifdef _WIN32
        _setmode(_fileno(state->in), _O_BINARY);
        _setmode(_fileno(state->out), _O_BINARY);
#endif
        state->running = true;
        state->joined = false;
        state->stdout_buffer.clear();
        state->stderr_tail.clear();
        state->reader_stop = false;
        { std::lock_guard<std::mutex> lock(state->replies_mutex); state->reader_error.clear(); }
        state->reader = std::thread([this] {
            while (!state->reader_stop) {
                json message; std::string failure;
                if (!read_json_rpc_message_from_subprocess(state->proc, state->stdout_buffer, message, failure,
                        std::chrono::steady_clock::now() + std::chrono::milliseconds(50), [this] { return process_alive(); })) {
                    if (failure == "MCP request timeout") { collect_stderr_tail(); continue; }
                    std::lock_guard<std::mutex> lock(state->replies_mutex);
                    state->reader_error = failure; state->replies_changed.notify_all(); return;
                }
                std::lock_guard<std::mutex> lock(state->replies_mutex);
                try {
                    if (message.contains("id") && message["id"].is_number_integer() && (message.contains("result") || message.contains("error"))) {
                        const auto found = state->pending.find(message["id"].get<int>());
                        if (found != state->pending.end()) { found->second->response = message; found->second->ready = true; }
                    }
                    const auto body = message.contains("result") ? message["result"] : message.value("params", json::object());
                    const auto subscription_id = body.value("_meta", json::object()).value("io.modelcontextprotocol/subscriptionId", json());
                    if (subscription_id.is_number_integer()) {
                        const auto found = state->subscriptions.find(subscription_id.get<int>());
                        if (found != state->subscriptions.end() && !found->second->overflow) {
                            const auto size = message.dump().size();
                            if (found->second->messages.size() >= 64 || size > 1024 * 1024 - found->second->bytes) found->second->overflow = true;
                            else { found->second->messages.push_back(std::move(message)); found->second->bytes += size; }
                        }
                    } else if (message.contains("error") && message.value("id", json()).is_number_integer()) {
                        const auto found = state->subscriptions.find(message["id"].get<int>());
                        if (found != state->subscriptions.end()) found->second->overflow = true;
                    }
                } catch (...) { state->reader_error = "Invalid MCP multiplexed message"; }
                state->replies_changed.notify_all();
            }
        });
    }

    if (config.probe_modern && !state->probed) {
        state->probed = true; state->modern = true;
        if (!agent_mcp_probe_peer([this](const auto & method, const auto & params, auto & out, auto & failure, auto limit) {
                return send_request(method, params, out, failure, limit, true);
            }, state->modern, state->capabilities, error, deadline)) {
            state->modern = false;
            if (!state->running) return ensure_started(error, deadline);
            state->probed = false;
            return false;
        }
        if (state->modern) { state->initialized = true; return true; }
    }
    json response;
    if (!send_request("initialize", make_mcp_initialize_params(), response, error, deadline)) {
        return false;
    }

    if (!response.contains("result") || !response["result"].is_object()) {
        error = "MCP initialize response did not contain a result object";
        return false;
    }

    if (!common_mcp_is_supported_protocol_version(response["result"].value("protocolVersion", ""))) {
        error = "MCP initialize response selected an unsupported protocol version";
        return false;
    }

    if (!send_notification("notifications/initialized", json::object(), error)) {
        return false;
    }

    state->initialized = true;
    return true;
}

bool agent_mcp_stdio_client::send_notification(
        const std::string & method,
        const json & params,
        std::string & error) {
    std::lock_guard<std::mutex> write_lock(state->request_mutex);
    std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
    if (!state->running || !state->in) {
        error = "MCP stdio client is not writable";
        return false;
    }
    return write_mcp_stdio_message(
        state->in,
        make_mcp_jsonrpc_notification(method, state->modern ? agent_mcp_modern_params(params) : params),
        error);
}

bool agent_mcp_stdio_client::send_request(
        const std::string & method,
        const json & params,
        json & response,
        std::string & error,
        std::optional<std::chrono::steady_clock::time_point> deadline, bool allow_rpc_error) {
    response = json(); deadline = effective_deadline(deadline);
    int id; auto slot = std::make_shared<impl::response_slot>();
    {
        std::lock_guard<std::mutex> write_lock(state->request_mutex);
        std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
        if (!state->running || !state->in) { error = "MCP stdio client is not running"; return false; }
        id = state->next_request_id++;
        { std::lock_guard<std::mutex> lock(state->replies_mutex);
          if (state->pending.size() >= 64) { error = "MCP pending request capacity exceeded"; return false; }
          state->pending.emplace(id, slot); }
        if (!write_mcp_stdio_message(state->in,
                make_mcp_jsonrpc_request(id, method, state->modern ? agent_mcp_modern_params(params) : params), error)) {
            std::lock_guard<std::mutex> lock(state->replies_mutex); state->pending.erase(id); return false;
        }
    }
    bool timed_out = false;
    {
        std::unique_lock<std::mutex> lock(state->replies_mutex);
        const auto ready = [&] { return slot->ready || state->reader_stop || !state->reader_error.empty(); };
        if (deadline) timed_out = !state->replies_changed.wait_until(lock, *deadline, ready);
        else state->replies_changed.wait(lock, ready);
        state->pending.erase(id);
        if (slot->ready) response = slot->response;
        else error = timed_out ? "MCP request timeout" : state->reader_error.empty() ? "MCP connection closed" : state->reader_error;
    }
    if (timed_out) {
        std::lock_guard<std::mutex> write_lock(state->request_mutex);
        state->reader_stop = true; state->replies_changed.notify_all();
        if (state->reader.joinable()) state->reader.join();
        std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
        if (state->running) {
            subprocess_terminate(&state->proc); state->initialized = false;
            collect_stderr_tail();
            state->joined = terminate_process_until(std::chrono::steady_clock::now() +
                std::chrono::milliseconds(config.shutdown_timeout_ms ? config.shutdown_timeout_ms : 100));
            subprocess_destroy(&state->proc); state->running = false;
            state->in = state->out = state->err = nullptr;
        }
        error = "MCP request timeout; server process terminated"; return false;
    }
    if (response.is_null()) {
        std::lock_guard<std::mutex> write_lock(state->request_mutex);
        collect_stderr_tail(); capture_exit_if_needed(); error = with_transport_context(error); return false;
    }
    if (response.contains("error") && !allow_rpc_error) {
        error = "MCP server returned JSON-RPC error: " + response["error"].dump(); return false;
    }
    error.clear(); return true;
}

std::optional<std::chrono::steady_clock::time_point> agent_mcp_stdio_client::effective_deadline(
        std::optional<std::chrono::steady_clock::time_point> deadline) const {
    if (deadline.has_value() || config.request_timeout_ms == 0) {
        return deadline;
    }
    return std::chrono::steady_clock::now() + std::chrono::milliseconds(config.request_timeout_ms);
}

bool agent_mcp_stdio_client::terminate_process_until(std::chrono::steady_clock::time_point deadline) {
    if (!state || !state->running || state->joined) {
        return true;
    }

    while (std::chrono::steady_clock::now() < deadline) {
        if (!process_alive()) {
            int code = 1; subprocess_join(&state->proc, &code); state->exit_code = code;
            state->joined = true;
            // subprocess_join() closes the child's stdin stream.
            state->in = nullptr;
            return true;
        }
        collect_stderr_tail();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    return false;
}

void agent_mcp_stdio_client::shutdown_process() {
    if (!state) {
        return;
    }

    if (state->running) {
        std::string ignored_error;
        json ignored_response;
        if (state->initialized && !state->modern) {
            std::optional<std::chrono::steady_clock::time_point> shutdown_deadline;
            if (config.shutdown_timeout_ms > 0) {
                shutdown_deadline = std::chrono::steady_clock::now() +
                    std::chrono::milliseconds(config.shutdown_timeout_ms);
            }
            send_request("shutdown", json::object(), ignored_response, ignored_error, shutdown_deadline);
            send_notification("exit", json::object(), ignored_error);
        }
        state->reader_stop = true; state->replies_changed.notify_all();
        if (state->reader.joinable()) state->reader.join();
        std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
        state->in = state->proc.stdin_file;
        if (state->in != nullptr) {
            std::fclose(state->in);
            state->in = nullptr;
            // subprocess_destroy() owns this field as well.  Clear it after
            // closing the stream so the underlying FILE is not freed twice.
            state->proc.stdin_file = nullptr;
        }
        collect_stderr_tail();
        if (!state->joined) {
            if (process_alive()) {
                subprocess_terminate(&state->proc);
            }
            const auto terminate_deadline = std::chrono::steady_clock::now() +
                std::chrono::milliseconds(config.shutdown_timeout_ms > 0 ? config.shutdown_timeout_ms : 100);
            state->joined = terminate_process_until(terminate_deadline);
        }
        collect_stderr_tail();
        subprocess_destroy(&state->proc);
    }

    state->running = false;
    state->initialized = false;
    state->out = nullptr;
    state->err = nullptr;
}

void agent_mcp_stdio_client::collect_stderr_tail() {
    if (!state || !state->running) {
        return;
    }

    std::lock_guard<std::mutex> stderr_lock(state->stderr_mutex);
    char buffer[512];
    for (;;) {
        const unsigned count = subprocess_read_stderr(&state->proc, buffer, sizeof(buffer));
        if (count == 0) {
            break;
        }
        append_tail(state->stderr_tail, buffer, count, impl::max_stderr_tail_bytes);
        if (count < sizeof(buffer)) {
            break;
        }
    }
}

void agent_mcp_stdio_client::capture_exit_if_needed() {
    std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
    if (!state || !state->running || state->joined) {
        return;
    }

    if (process_alive()) {
        for (int attempt = 0; attempt < 5; ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            collect_stderr_tail();
            if (!process_alive()) {
                break;
            }
        }
        if (process_alive()) {
            return;
        }
    }

    collect_stderr_tail();
    int code = 1; subprocess_join(&state->proc, &code); state->exit_code = code;
    state->joined = true;
    // subprocess_join() closes the child's stdin stream.
    state->in = nullptr;
}

std::string agent_mcp_stdio_client::with_transport_context(const std::string & base_error) const {
    std::ostringstream oss;
    oss << base_error;

    if (state) {
        if (state->joined) {
            oss << " (exit_code=" << state->exit_code << ")";
        } else if (state->running && !process_alive()) {
            oss << " (server exited)";
        }

        std::lock_guard<std::mutex> stderr_lock(state->stderr_mutex);
        if (!state->stderr_tail.empty()) {
            oss << " stderr_tail=" << json(state->stderr_tail).dump();
        }
    }

    return oss.str();
}

bool agent_mcp_stdio_client::list_tools(
        const agent_tool_context & context,
        std::vector<mcp_agent_tool_definition> & tools,
        std::string & error) {
    tools.clear();
    if (context.execution_control.should_stop()) {
        error = context.execution_control.stop_reason();
        return false;
    }
    const auto deadline = mcp_request_deadline(
        context,
        context.execution_control.timeout_policy.mcp_request_timeout_ms > 0
            ? context.execution_control.timeout_policy.mcp_request_timeout_ms
            : config.request_timeout_ms);
    if (!ensure_started(error, deadline)) {
        return false;
    }

    json response;
    if (!send_request("tools/list", json::object(), response, error, deadline)) {
        return false;
    }

    const auto & result = response["result"];
    if (!result.is_object() || !result.contains("tools") || !result["tools"].is_array()) {
        collect_stderr_tail();
        capture_exit_if_needed();
        error = with_transport_context("MCP tools/list response did not contain a tools array");
        return false;
    }

    for (const auto & item : result["tools"]) {
        mcp_agent_tool_definition definition;
        std::string definition_error;
        if (!parse_mcp_tool_definition(config.server_name, item, definition, definition_error)) {
            continue;
        }
        if (!config.allowed_tools.empty() &&
                std::find(config.allowed_tools.begin(), config.allowed_tools.end(), definition.name) ==
                    config.allowed_tools.end()) {
            continue;
        }
        tools.push_back(std::move(definition));
    }

    error.clear();
    return true;
}

bool agent_mcp_stdio_client::call_tool(
        const agent_tool_context & context,
        const mcp_agent_tool_definition & tool,
        const std::string & arguments_json,
        mcp_agent_tool_call_result & result,
        std::string & error) {
    result = {};
    if (context.execution_control.should_stop()) {
        error = context.execution_control.stop_reason();
        return false;
    }
    const auto deadline = mcp_request_deadline(
        context,
        context.execution_control.timeout_policy.mcp_request_timeout_ms > 0
            ? context.execution_control.timeout_policy.mcp_request_timeout_ms
            : config.request_timeout_ms);
    if (!ensure_started(error, deadline)) {
        return false;
    }

    json arguments = json::object();
    if (!arguments_json.empty()) {
        arguments = json::parse(arguments_json, nullptr, false);
        if (arguments.is_discarded() || !arguments.is_object()) {
            error = "MCP tool arguments must be a JSON object";
            return false;
        }
    }

    json terminal;
    auto deadline_limit = context.execution_control.deadline;
    if (!deadline_limit) deadline_limit = std::chrono::steady_clock::now() + std::chrono::milliseconds(config.request_timeout_ms ? config.request_timeout_ms : 30000);
    if (!agent_mcp_remote_call([this](const auto & method, const auto & params, auto & out, auto & failure, auto limit) {
            return send_request(method, params, out, failure, limit);
        }, context, config.server_name, make_mcp_tools_call_params(tool.name, arguments), terminal, error, deadline_limit)) return false;
    if (!parse_mcp_tool_call_result(terminal, result, error)) {
        collect_stderr_tail();
        capture_exit_if_needed();
        error = with_transport_context(error);
        return false;
    }

    error.clear();
    return true;
}

bool agent_mcp_stdio_client::list_resources(
        std::vector<mcp_agent_resource_definition> & resources,
        std::string & error) {
    resources.clear();
    if (!ensure_started(error)) {
        return false;
    }

    json response;
    if (!send_request("resources/list", json::object(), response, error)) {
        return false;
    }

    const auto & rpc_result = response["result"];
    if (!parse_mcp_resources_list_result(rpc_result, resources, error)) {
        collect_stderr_tail();
        capture_exit_if_needed();
        error = with_transport_context(error);
        return false;
    }

    error.clear();
    return true;
}

bool agent_mcp_stdio_client::read_resource(
        const std::string & uri,
        mcp_agent_resource_read_result & result,
        std::string & error) {
    result = {};
    if (!ensure_started(error)) {
        return false;
    }

    json response;
    if (!send_request(
            "resources/read",
            make_mcp_resources_read_params(uri),
            response,
            error)) {
        return false;
    }

    const auto & rpc_result = response["result"];
    if (!parse_mcp_resource_read_result(rpc_result, result, error)) {
        collect_stderr_tail();
        capture_exit_if_needed();
        error = with_transport_context(error);
        return false;
    }

    error.clear();
    return true;
}

bool agent_mcp_stdio_client::protocol_request(const agent_tool_context & context, const std::string & method,
        const json & params, json & result, std::string & error) {
    if (!agent_mcp_host_protocol_method(method)) { error = "Unsupported host MCP protocol method"; return false; }
    const auto deadline = mcp_request_deadline(context, config.request_timeout_ms);
    if (!ensure_started(error, deadline)) return false;
    if (!state->modern && method.rfind("skills/", 0) == 0) { error = "Legacy MCP peer has no Skills protocol"; return false; }
    json reply;
    if (!send_request(method, params, reply, error, deadline) || !reply.contains("result")) return false;
    agent_mcp_response decoded;
    if (!agent_mcp_parse_response(reply["result"], decoded, error)) return false;
    result = decoded.value; return true;
}

bool agent_mcp_stdio_client::listen(const agent_tool_context & context, const json & filters,
        std::function<bool(const json &)> receive, std::function<bool()> stop, std::string & error) {
    if (!ensure_started(error, context.execution_control.deadline)) return false;
    if (!state->modern || !filters.is_object()) { error = "Modern subscriptions require a modern peer and object filter"; return false; }
    int id; auto slot = std::make_shared<impl::subscription_slot>();
    {
        std::lock_guard<std::mutex> writing(state->request_mutex);
        std::lock_guard<std::recursive_mutex> process_lock(state->process_mutex);
        id = state->next_request_id++;
        { std::lock_guard<std::mutex> lock(state->replies_mutex);
          if (state->subscriptions.size() >= 8) { error = "MCP subscription capacity exceeded"; return false; }
          state->subscriptions.emplace(id, slot); }
        if (!write_mcp_stdio_message(state->in, make_mcp_jsonrpc_request(id, "subscriptions/listen",
                agent_mcp_modern_params({{"notifications", filters}})), error)) {
            std::lock_guard<std::mutex> lock(state->replies_mutex); state->subscriptions.erase(id); return false;
        }
    }
    agent_mcp_subscription_observer observer(id, filters); bool ok = true;
    while (!context.execution_control.should_stop() && !(stop && stop())) {
        json next;
        {
            std::unique_lock<std::mutex> lock(state->replies_mutex);
            state->replies_changed.wait_for(lock, std::chrono::milliseconds(50), [&] {
                return !slot->messages.empty() || slot->overflow || state->reader_stop || !state->reader_error.empty(); });
            if (slot->overflow || state->reader_stop || !state->reader_error.empty()) {
                error = slot->overflow ? "MCP subscription rejected or consumer overflowed" : "MCP subscription connection closed"; ok = false; break;
            }
            if (slot->messages.empty()) continue;
            next = std::move(slot->messages.front()); slot->messages.pop_front(); slot->bytes -= next.dump().size();
        }
        if (!observer.consume(next, receive, error)) { ok = error.empty(); break; }
        if (observer.completed()) break;
    }
    { std::lock_guard<std::mutex> lock(state->replies_mutex); state->subscriptions.erase(id); }
    std::string ignored; send_notification("notifications/cancelled", {{"requestId", id}}, ignored);
    return ok;
}

bool agent_mcp_stdio_client::process_alive() const {
    // subprocess_alive may reap the child and close stdin. Serialize it with
    // writers and synchronize our borrowed FILE pointer immediately.
    std::lock_guard<std::recursive_mutex> lock(state->process_mutex);
    const bool alive = subprocess_alive(&state->proc) != 0;
    state->in = state->proc.stdin_file;
    if (!alive && !state->joined) {
        int code = 1; subprocess_join(&state->proc, &code); state->exit_code = code;
        state->joined = true; state->in = state->proc.stdin_file;
    }
    return alive;
}
