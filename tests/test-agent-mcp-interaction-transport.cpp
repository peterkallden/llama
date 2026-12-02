#include "tools/agent/mcp/agent-mcp-http-server.h"
#include "tools/agent/mcp/agent-mcp-agent-tools.h"
#include "tools/agent/tooling/agent-tool-provider.h"
#include "agent/interaction.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <atomic>
#include <future>
using json = agent_mcp_json;
static void check(bool valid, const std::string & message) { if (!valid) throw std::runtime_error(message); }
class fixture_store : public common_agent_data_store {
    std::map<std::string, common_agent_task_row> rows;
public:
    bool supports_task_records() const override { return true; }
    bool execute(const std::string &, const std::string &, std::string &, std::string &) override { return false; }
    bool load_task_records(std::vector<common_agent_task_row> & out, std::string &) override { for (const auto & p : rows) out.push_back(p.second); return true; }
    bool publish_task_record(const common_agent_task_row & in, uint64_t expected, common_agent_task_row & out, std::string &) override {
        if ((rows.count(in.id) ? rows[in.id].revision : 0) != expected) return false;
        out = {in.id, expected + 1, in.payload}; rows[in.id] = out; return true;
    }
    bool erase_task_record(const std::string & id, uint64_t revision, std::string &) override {
        if (!rows.count(id) || rows[id].revision != revision) return false; rows.erase(id); return true;
    }
};
static json metadata(bool tasks) {
    json caps = {{"elicitation", {{"form", json::object()}}}};
    if (tasks) caps["extensions"]["io.modelcontextprotocol/tasks"] = json::object();
    return {{"io.modelcontextprotocol/protocolVersion", "2026-07-28"}, {"io.modelcontextprotocol/clientCapabilities", caps}};
}
int main(int argc, char ** argv) {
    check(argc == 2, "stdio executable required");
    fixture_store backend; auto tasks = std::make_shared<agent_mcp_task_store>(60000, 10, &backend);
    std::atomic<int> starts{0}, effects{0}; std::string error;
    agent_mcp_server_tool_registry registry; check(agent_mcp_register_agent_tools(registry, {}, error), error);
    agent_mcp_http_server_options options; options.task_store = tasks; options.tasks_enabled = true; options.agent_tools_enabled = true;
    options.bearer_token = "isolated-fixture-token"; options.default_policy.caller_id = "fixture"; options.default_policy.project_id = "project";
    options.submit_agent_tool = [&](const auto & owner, const std::string & tool, const json & args, auto & store, auto & snapshot,
            std::string & failure, uint64_t ttl, bool supports_input) {
        check(supports_input, "form support not negotiated");
        auto state = std::make_shared<common_agent_interaction_state>(); auto finished = std::make_shared<bool>(false);
        const json questions = {{"answer", {{"method", "elicitation/create"}, {"params", {{"message", "Select target"},
            {"requestedSchema", {{"type", "object"}, {"properties", {{"target", {{"type", "string"}, {"enum", json::array({"a", "b"})}}}}},
                {"required", json::array({"target"})}}}}}}}};
        check(state->require("op", questions, "", "", failure), failure);
        return store.create_external(owner, tool, "request", "turn", [&, state, finished](auto admit, auto & operation, std::string & e) {
            if (!admit(e)) return false; ++starts; operation.interaction = state;
            operation.poll = [state, finished](bool & ready, auto & completion, std::string &) {
                ready = true; if (*finished) completion.result = {{"isError", false}, {"content", json::array({{{"type", "text"}, {"text", "done"}}})}}; return true;
            };
            operation.resume = [&, state, finished](const auto &, std::string &) {
                check(state->responses("op").has_value(), "resume had no validated reply"); ++effects; *finished = true; return true;
            };
            operation.cancel = [state](std::string &) { state->cancel(); return true; }; return true;
        }, snapshot, failure, ttl, agent_mcp_task_request_fingerprint(tool, args));
    };
    agent_mcp_http_server server(std::move(registry), options); check(server.bind(error), error);
    std::thread listener([&] { std::string e; server.listen(e); });
    struct stop_guard { agent_mcp_http_server & server; std::thread & thread; ~stop_guard() { server.stop(); thread.join(); } } stop{server, listener};
    const auto url = "http://127.0.0.1:" + std::to_string(server.port());
    httplib::Client raw(url); raw.set_read_timeout(10);
    const auto request = [&](json params) {
        params["_meta"] = metadata(false);
        auto response = raw.Post("/mcp", {{"Authorization", "Bearer isolated-fixture-token"}, {"MCP-Protocol-Version", "2026-07-28"},
            {"Mcp-Method", "tools/call"}, {"Mcp-Name", "delegate_task"}},
            json{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", params}}.dump(), "application/json");
        check(bool(response), "HTTP request failed"); return json::parse(response->body);
    };
    json params = {{"name", "delegate_task"}, {"arguments", {{"task", "fixture"}}}};
    auto response = request(params); check(response.contains("result") && response["result"]["resultType"] == "input_required", response.dump());
    params["requestState"] = response["result"]["requestState"];
    params["inputResponses"] = {{"answer", {{"action", "accept"}, {"content", {{"target", "a"}}}}}};
    auto changed = params; changed["arguments"]["task"] = "different";
    check(request(changed).contains("error") && effects == 0, "opaque state authorized changed arguments");
    response = request(params); check(response.contains("result") && response["result"]["isError"] == false && effects == 1, response.dump());
    check(request(params).contains("result") && effects == 1 && starts == 1, "duplicate MRTR reply repeated side effect");

    agent_mcp_http_client_config config; config.url = url + "/mcp"; config.bearer_token = "isolated-fixture-token"; config.probe_modern = true;
    agent_mcp_http_client client(config); agent_tool_context context; context.request_id = "host";
    context.execution_control.interaction = std::make_shared<common_agent_interaction_state>();
    std::vector<mcp_agent_tool_definition> tools; check(client.list_tools(context, tools, error), error);
    const auto find = [](const auto & list) { for (const auto & tool : list) if (tool.name == "delegate_task") return tool; throw std::runtime_error("agent tool absent"); };
    const auto exercise = [&](auto & peer, const auto & tool, agent_tool_context & ctx) {
        mcp_agent_tool_call_result outcome;
        check(!peer.call_tool(ctx, tool, R"({"task":"fixture"})", outcome, error) && ctx.execution_control.interaction->pending(), "remote Task did not yield form");
        const auto pending = ctx.execution_control.interaction->pending();
        std::promise<void> acknowledged; auto acknowledged_future = acknowledged.get_future();
        std::atomic<bool> stop_listening{false}, completed_notice{false};
        std::string listen_error; bool listened = false;
        std::thread subscription([&] {
            listened = peer.listen(ctx, {{"taskIds", json::array({pending->remote_task_id})}}, [&](const json & message) {
                if (message.value("method", "") == "notifications/subscriptions/acknowledged") acknowledged.set_value();
                if (message.value("method", "") == "notifications/tasks" && message["params"].value("status", "") == "completed") {
                    completed_notice = true; return false;
                }
                return true;
            }, [&] { return stop_listening.load(); }, listen_error);
        });
        struct join_guard { std::thread & thread; std::atomic<bool> & stop; ~join_guard() { stop = true; if (thread.joinable()) thread.join(); } } join{subscription, stop_listening};
        check(acknowledged_future.wait_for(std::chrono::seconds(5)) == std::future_status::ready, "subscription was not acknowledged");
        std::vector<mcp_agent_tool_definition> during_wait;
        check(peer.list_tools(ctx, during_wait, error) && !during_wait.empty(), "subscription blocked ordinary RPC");
        check(ctx.execution_control.interaction->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"target", "a"}}}}}}, error), error);
        check(peer.call_tool(ctx, tool, R"({"task":"fixture"})", outcome, error) && outcome.ok && outcome.text_content == "done", error);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!completed_notice && std::chrono::steady_clock::now() < until) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        stop_listening = true; subscription.join();
        check(listened && completed_notice, "Task completion notification missing: " + listen_error);
        ctx.execution_control.interaction->release_resources();
    };
    exercise(client, find(tools), context); check(starts == 2 && effects == 2, "HTTP Task replayed initial execution");
    const auto path = std::filesystem::temp_directory_path() / (agent_mcp_new_operation_id() + ".json");
    struct file_guard { std::filesystem::path path; ~file_guard() { std::filesystem::remove(path); } } cleanup{path};
    std::ofstream(path) << json{{"schema_version", 1}, {"tools", {{"profile", "minimal"}, {"providers", json::array({
        {{"type", "mcp"}, {"id", "tasks"}, {"transport", "http"}, {"url", url + "/mcp"}, {"required", true},
            {"auth", {{"type", "bearer"}, {"token_env", "LLAMA_MCP_INTERACTION_FIXTURE"}}}, {"allowed_tools", json::array({"delegate_task"})}}})}}}}.dump();
#ifdef _WIN32
    _putenv_s("LLAMA_MCP_INTERACTION_FIXTURE", "isolated-fixture-token");
#else
    setenv("LLAMA_MCP_INTERACTION_FIXTURE", "isolated-fixture-token", 1);
#endif
    agent_mcp_stdio_client_config stdio_config; stdio_config.probe_modern = true;
    stdio_config.command_line = {argv[1], "--config", path.string(), "--task-provider", "tasks", "--backend", "in-memory", "--plan-backend", "in-memory"};
    agent_mcp_stdio_client stdio(stdio_config); agent_tool_context stdio_context;
    stdio_context.execution_control.interaction = std::make_shared<common_agent_interaction_state>();
    check(stdio.list_tools(stdio_context, tools, error), error); exercise(stdio, find(tools), stdio_context);
    check(starts == 3 && effects == 3, "stdio Task replayed initial execution");
    std::cout << "HTTP MRTR and HTTP/stdio Task input resume exactly once; request binding preserved\n";
}
