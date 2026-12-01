#include "agent-mcp-stdio-server.h"

#include "agent-mcp-server-protocol.h"
#include "agent-mcp-protocol.h"
#include "agent-mcp-agent-tools.h"

#include <utility>
#include <thread>
#include <chrono>

agent_mcp_stdio_server::agent_mcp_stdio_server(
        agent_mcp_server_tool_registry registry,
        agent_mcp_stdio_server_options options)
    : registry_(std::move(registry))
    , options_(std::move(options)) {}

int agent_mcp_stdio_server::run(FILE * input, FILE * output, FILE * diagnostics) {
    bool shutdown_requested = false;
    agent_mcp_json legacy_capabilities = agent_mcp_json::object();
    std::string legacy_version = common_mcp_negotiate_protocol_version(options_.protocol_version);
    if (legacy_version.empty()) legacy_version = common_mcp_default_protocol_version();
    for (;;) {
        agent_mcp_json message;
        std::string error;
        if (!agent_mcp_read_json_rpc_message(input, message, error)) {
            if (!error.empty() && diagnostics != nullptr) {
                std::fprintf(diagnostics, "%s: %s\n", options_.server_name.c_str(), error.c_str());
                std::fflush(diagnostics);
            }
            return error.empty() ? 0 : 1;
        }

        agent_mcp_request_context context;
        agent_mcp_json rejection;
        if (!agent_mcp_normalize_request(message, context, rejection)) {
            if (message.contains("id") && !agent_mcp_write_json_rpc_message(output, rejection, error)) return 1;
            continue;
        }
        if (!context.modern) { context.version = legacy_version; context.client_capabilities = legacy_capabilities; }
        context.transport = "stdio";
        context.caller = options_.caller_policy;
        const std::string method = message.value("method", "");
        if (method == "exit") {
            return shutdown_requested ? 0 : 1;
        }
        if (!message.contains("id")) {
            continue;
        }

        const auto & id = message["id"];
        agent_mcp_json response;

        if (method == "initialize") {
            const auto params = message.value("params", agent_mcp_json::object());
            std::string version = common_mcp_negotiate_protocol_version(params.value("protocolVersion", ""));
            if (version.empty()) {
                version = common_mcp_negotiate_protocol_version(options_.protocol_version);
                if (version.empty()) version = common_mcp_default_protocol_version();
            }
            legacy_version = version;
            legacy_capabilities = params.value("capabilities", agent_mcp_json::object());
            agent_mcp_json capabilities = {{"tools", agent_mcp_json::object()}};
            if (options_.list_resources) capabilities["resources"] = agent_mcp_json::object();
            if (options_.task_forward && version == "2025-11-25") capabilities["tasks"] = {
                {"list", agent_mcp_json::object()}, {"cancel", agent_mcp_json::object()},
                {"requests", {{"tools", {{"call", agent_mcp_json::object()}}}}}};

            capabilities["extensions"]["io.modelcontextprotocol/ui"] = {
                {"mimeTypes", agent_mcp_json::array({"text/html;profile=mcp-app"})},
            };
            response = agent_mcp_make_json_rpc_result(id, {
                {"protocolVersion", version},
                {"capabilities", std::move(capabilities)},
                {"serverInfo", {
                    {"name", options_.server_name},
                    {"version", options_.server_version},
                }},
            });
            if (!agent_mcp_write_json_rpc_message(output, response, error)) {
                return 1;
            }
            if (options_.exit_after_initialize) {
                if (diagnostics != nullptr) {
                    std::fprintf(diagnostics, "%s: exiting after initialize\n", options_.server_name.c_str());
                    std::fflush(diagnostics);
                }
                return 9;
            }
            continue;
        }

        if (method == "server/discover") {
            response = agent_mcp_make_json_rpc_result(id, agent_mcp_discover(
                options_.server_name, options_.server_version, bool(options_.list_resources), bool(options_.skills), bool(options_.task_forward)));
        } else if (method == "ping") {
            response = agent_mcp_make_json_rpc_result(id, agent_mcp_json::object());
        } else if (method == "shutdown") {
            shutdown_requested = true;
            response = agent_mcp_make_json_rpc_result(id, agent_mcp_json::object());
        } else if (method == "tools/list") {
            if (options_.hang_on_tools_list) {
                for (;;) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
            }
            if (options_.emit_malformed_tools_list) {
                if (diagnostics != nullptr) {
                    std::fprintf(diagnostics, "%s: emitting malformed tools/list payload\n", options_.server_name.c_str());
                    std::fflush(diagnostics);
                }
                if (!agent_mcp_write_malformed_json_rpc_result(output, id, error)) {
                    return 1;
                }
                return 11;
            }
            response = agent_mcp_make_json_rpc_result(id, agent_mcp_render_tools_list_result(registry_, agent_mcp_ui_capability(context)));
        } else if (method == "resources/list") {
            if (!options_.list_resources) {
                response = agent_mcp_make_json_rpc_error(id, -32601, "method not found");
            } else {
                agent_mcp_json result;
                if (!options_.list_resources(context, message.value("params", agent_mcp_json::object()), result, error)) {
                    response = agent_mcp_make_json_rpc_error(id, -32000, error.empty() ? "resources/list failed" : error);
                } else {
                    response = agent_mcp_make_json_rpc_result(id, std::move(result));
                }
            }
        } else if (method == "resources/read") {
            if (!options_.read_resource) {
                response = agent_mcp_make_json_rpc_error(id, -32601, "method not found");
            } else {
                const auto params = message.value("params", agent_mcp_json::object());
                agent_mcp_json result;
                if (!options_.read_resource(context, params, result, error)) {
                    response = agent_mcp_make_json_rpc_error(id, context.modern ? -32602 : -32000, error.empty() ? "resources/read failed" : error);
                } else {
                    response = agent_mcp_make_json_rpc_result(id, std::move(result));
                }
            }
        } else if (method == "skills/list" || method == "skills/get") {
            agent_mcp_json result;
            const auto extensions = context.client_capabilities.value("extensions", agent_mcp_json::object());
            if (!context.modern || !options_.skills) response = agent_mcp_make_json_rpc_error(id, -32601, "method not found");
            else if (!extensions.is_object() || !extensions.contains("io.modelcontextprotocol/skills"))
                response = agent_mcp_make_json_rpc_error(id, -32021, "Skills client capability is required");
            else if (!options_.skills(context, method, message.value("params", agent_mcp_json::object()), result, error))
                response = agent_mcp_make_json_rpc_error(id, -32602, error);
            else response = agent_mcp_make_json_rpc_result(id, std::move(result));
        } else if (options_.task_forward && (method.rfind("tasks/", 0) == 0 ||
                (method == "tools/call" && agent_mcp_is_agent_tool(message.value("params", agent_mcp_json::object()).value("name", ""))))) {
            const auto params = message.value("params", agent_mcp_json::object());
            if (method == "tools/call" && !registry_.validate_tool_arguments(params.value("name", ""),
                    params.value("arguments", agent_mcp_json::object()), error)) {
                response = agent_mcp_make_json_rpc_error(id, -32602, error);
            } else if (!options_.task_forward(context, message, response, error)) {
                response = agent_mcp_make_json_rpc_error(id, -32603, error.empty() ? "Task provider failed" : error);
            }
        } else if (method == "tools/call") {
            const auto params = message.value("params", agent_mcp_json::object());
            const std::string name = params.value("name", "");
            const auto arguments = params.value("arguments", agent_mcp_json::object());
            agent_mcp_server_tool_result tool_result;
            if (!registry_.call_tool(name, arguments, tool_result, error)) {
                const bool not_found = error.rfind("unknown MCP server tool:", 0) == 0;
                if (tool_result.failure_code.empty()) {
                    tool_result.failure_code = not_found ? "tool.not_found" : "tool.invalid_arguments";
                    tool_result.failure_class = not_found ? "not_found" : "validation";
                }
                if (tool_result.safe_summary.empty()) {
                    tool_result.safe_summary = not_found
                        ? "MCP tool was not found."
                        : "MCP tool call is invalid.";
                }
                if (tool_result.raw_diagnostic.empty()) tool_result.raw_diagnostic = error;
                agent_mcp_set_tool_call_result(
                    tool_result,
                    false,
                    tool_result.structured_content,
                    tool_result.safe_summary,
                    tool_result.failure_code,
                    tool_result.failure_class,
                    tool_result.retryable,
                    tool_result.raw_diagnostic,
                    tool_result.content);
            }
            response = agent_mcp_make_json_rpc_result(id, agent_mcp_render_tool_call_result(tool_result));
        } else {
            response = agent_mcp_make_json_rpc_error(id, -32601, "method not found");
        }

        agent_mcp_adapt_response(context, method, response);
        if (!agent_mcp_write_json_rpc_message(output, response, error)) {
            return 1;
        }
    }
}
