#include "agent-mcp-server-protocol.h"
#include "agent-mcp-protocol.h"
#include "common/base64.hpp"

bool agent_mcp_read_json_rpc_message(
        FILE * stream,
        agent_mcp_json & message,
        std::string & error) {
    message = agent_mcp_json();
    error.clear();

    std::string line;
    for (;;) {
        const int ch = std::fgetc(stream);
        if (ch == EOF) {
            if (std::ferror(stream)) {
                error = "failed to read MCP stdio message";
            } else if (!line.empty()) {
                error = "incomplete MCP stdio message at end of stream";
            }
            return false;
        }
        line.push_back(static_cast<char>(ch));
        if (ch == '\n' || line.size() > common_mcp_max_stdio_message_bytes) {
            return parse_mcp_stdio_message(line, message, error) && error.empty();
        }
    }
}

bool agent_mcp_write_json_rpc_message(
        FILE * stream,
        const agent_mcp_json & message,
        std::string & error) {
    return write_mcp_stdio_message(stream, message, error);
}

bool agent_mcp_write_malformed_json_rpc_result(
        FILE * stream,
        const agent_mcp_json & id,
        std::string & error) {
    error.clear();
    const std::string body = std::string("{\"jsonrpc\":\"2.0\",\"id\":") + id.dump() + ",\"result\":";
    const std::string line = body + '\n';
    if (std::fwrite(line.data(), 1, line.size(), stream) != line.size()) {
        error = "failed to write malformed MCP JSON-RPC message";
        return false;
    }
    if (std::fflush(stream) != 0) {
        error = "failed to flush malformed MCP JSON-RPC message";
        return false;
    }
    return true;
}

agent_mcp_json agent_mcp_make_json_rpc_result(
        const agent_mcp_json & id,
        agent_mcp_json result) {
    return {
        {"jsonrpc", "2.0"},
        {"id", id},
        {"result", std::move(result)},
    };
}

agent_mcp_json agent_mcp_make_json_rpc_error(
        const agent_mcp_json & id,
        int code,
        std::string message) {
    return {
        {"jsonrpc", "2.0"},
        {"id", id},
        {"error", {
            {"code", code},
            {"message", std::move(message)},
        }},
    };
}

namespace {
agent_mcp_json supported_versions() {
    return agent_mcp_json::array({"2026-07-28", "2025-11-25", "2025-06-18", "2024-11-05"});
}
}

bool agent_mcp_normalize_request(const agent_mcp_json & message,
        agent_mcp_request_context & context, agent_mcp_json & rejection) {
    context = {};
    const auto id = message.is_object() ? message.value("id", agent_mcp_json()) : agent_mcp_json();
    const auto reject = [&](int code, const char * text) {
        rejection = agent_mcp_make_json_rpc_error(id, code, text);
        return false;
    };
    if (!message.is_object() || !message.contains("jsonrpc") || message["jsonrpc"] != "2.0" ||
            !message.contains("method") || !message["method"].is_string()) {
        return reject(-32600, "Invalid JSON-RPC request");
    }
    if (message.contains("params") && !message["params"].is_object()) {
        return reject(-32602, "params must be an object");
    }
    const auto params = message.value("params", agent_mcp_json::object());
    for (const auto * key : {"name", "uri", "protocolVersion", "taskId"})
        if (params.contains(key) && !params[key].is_string()) return reject(-32602, "name, uri and protocolVersion must be strings");
    if (params.contains("capabilities") && !params["capabilities"].is_object()) return reject(-32602, "capabilities must be an object");
    const auto meta = params.value("_meta", agent_mcp_json());
    if (!meta.is_null() && !meta.is_object()) return reject(-32602, "_meta must be an object");
    if (!meta.is_object() || !meta.contains("io.modelcontextprotocol/protocolVersion")) {
        if (message["method"] == "server/discover") return reject(-32602, "protocol metadata is required");
        return true;
    }
    context.modern = true;
    const auto & version = meta["io.modelcontextprotocol/protocolVersion"];
    if (!version.is_string()) return reject(-32602, "protocolVersion must be a string");
    context.version = version.get<std::string>();
    if (context.version != "2026-07-28") {
        reject(-32022, "Unsupported protocol version");
        rejection["error"]["data"] = {{"supported", supported_versions()}, {"requested", context.version}};
        return false;
    }
    if (!meta.contains("io.modelcontextprotocol/clientCapabilities") ||
            !meta["io.modelcontextprotocol/clientCapabilities"].is_object()) {
        return reject(-32602, "clientCapabilities must be an object");
    }
    context.client_capabilities = meta["io.modelcontextprotocol/clientCapabilities"];
    if (context.client_capabilities.contains("extensions") && !context.client_capabilities["extensions"].is_object())
        return reject(-32602, "client extensions must be an object");
    if (message.contains("id") && !(message["id"].is_string() || message["id"].is_number_integer()))
        return reject(-32600, "request id must be a string or integer");
    if (message["method"] == "initialize" || message["method"] == "exit" || message["method"] == "shutdown" ||
            (message["method"] == "tools/call" && params.contains("task"))) {
        return reject(-32601, "Method or extension is not supported for this protocol version");
    }
    return true;
}

agent_mcp_json agent_mcp_discover(const std::string & name, const std::string & version,
        bool resources, bool skills, bool tasks, bool apps_ready) {
    agent_mcp_json capabilities = {{"tools", agent_mcp_json::object()}};
    if (resources) capabilities["resources"] = agent_mcp_json::object();
    if (resources && apps_ready) capabilities["extensions"]["io.modelcontextprotocol/ui"] = {
        {"mimeTypes", agent_mcp_json::array({"text/html;profile=mcp-app"})}};
    if (tasks) capabilities["extensions"]["io.modelcontextprotocol/tasks"] = agent_mcp_json::object();
    if (skills) capabilities["extensions"]["io.modelcontextprotocol/skills"] = {{"directoryRead", false}};
    return {{"supportedVersions", supported_versions()}, {"capabilities", capabilities},
        {"_meta", {{"io.modelcontextprotocol/serverInfo", {{"name", name}, {"version", version}}}}}};
}

void agent_mcp_adapt_response(const agent_mcp_request_context & context,
        const std::string & method, agent_mcp_json & response) {
    if (!context.modern || !response.is_object() || !response.contains("result") || !response["result"].is_object()) return;
    auto & result = response["result"];
    if (!result.contains("resultType")) result["resultType"] = "complete";
    if (method == "server/discover" || method == "tools/list" || method == "resources/list" ||
            method == "resources/read" || method == "resources/templates/list" ||
            method == "skills/list" || method == "skills/get") {
        result["ttlMs"] = 0;
        result["cacheScope"] = "private";
    }
}

bool agent_mcp_header_matches(const std::string & header, const std::string & body) {
    if (header.size() >= 11 && header.compare(0, 9, "=?base64?") == 0 &&
            header.compare(header.size() - 2, 2, "?=") == 0) {
        try {
            const auto encoded = header.substr(9, header.size() - 11);
            const auto decoded = base64::decode(encoded);
            return base64::encode(decoded) == encoded && decoded == body;
        } catch (const std::exception &) {
            return false;
        }
    }
    if (!header.empty() && (header.front() == ' ' || header.front() == '\t' ||
            header.back() == ' ' || header.back() == '\t')) return false;
    for (unsigned char ch : header) if (ch != 9 && (ch < 32 || ch > 126)) return false;
    return header == body;
}

bool agent_mcp_ui_capability(const agent_mcp_request_context & context) {
    if (!context.modern) return true; // Preserve legacy presentation.
    const auto extensions = context.client_capabilities.value("extensions", agent_mcp_json::object());
    if (!extensions.is_object() || !extensions.contains("io.modelcontextprotocol/ui")) return false;
    const auto & ui = extensions["io.modelcontextprotocol/ui"];
    if (!ui.is_object() || !ui.contains("mimeTypes") || !ui["mimeTypes"].is_array()) return false;
    for (const auto & mime : ui["mimeTypes"]) if (mime == "text/html;profile=mcp-app") return true;
    return false;
}
