#include "tools/agent/daemon/agent-daemon-service.h"
#include "tools/agent/daemon/agent-daemon-dispatcher.h"
#include <future>
#include <chrono>
#include <iostream>
#include <utility>

#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << error << '\n'; return __LINE__; } } while (false)

int main() {
    std::string error;
    common_agent_daemon_runtime runtime;
    runtime.tool_executor = [](const common_agent_daemon_tool_payload & payload,
                              agent_tool_result & result, std::string &) {
        result.ok = true;
        common_runtime_resource_ref resource;
        resource.uri = "agent-resource://resource/" + payload.session.session_id;
        resource.name = "report.json";
        resource.mime_type = "application/vnd.llama-agent.document+json";
        result.resource_refs.push_back(resource);
        return true;
    };
    common_agent_daemon_service service(std::move(runtime));
    for (const auto * scope : {"a", "b"}) {
        common_agent_daemon_tool_payload payload;
        payload.session.namespace_id = std::string("namespace-") + scope;
        payload.session.session_id = std::string("session-") + scope;
        payload.project_id = std::string("project-") + scope;
        payload.tool_name = "investigate.report.compose";
        payload.mcp_app_call = true;
        common_agent_daemon_command command;
        command.type = common_agent_daemon_command_type::execute_tool;
        command.request_id = std::string("request-") + scope;
        command.tool = payload;
        common_agent_daemon_command_result result;
        CHECK(service.execute(command, result, error));
        bool found = false;
        for (const auto & event : service.take_internal_events()) {
            if (event.event_type != common_agent_daemon_event_type::tool_artifact_created) continue;
            found = true;
            CHECK(event.request_id == command.request_id);
            CHECK(event.namespace_id == payload.session.namespace_id);
            CHECK(event.project_id == payload.project_id);
            CHECK(event.session_id == payload.session.session_id);
            CHECK(event.turn_id.empty());
            CHECK(event.resource_uri == "agent-resource://resource/" + payload.session.session_id);
            CHECK(event.resource_mime_type == "application/vnd.llama-agent.document+json");
        }
        CHECK(found);
    }
    {
        // Control reads/replies/cancellation must not wait behind the work
        // whose state they inspect. Ordinary tools retain the worker queue.
        std::promise<void> entered, release;
        auto release_work = release.get_future().share();
        common_agent_daemon_runtime controlled;
        controlled.tool_executor = [&](const common_agent_daemon_tool_payload & payload, agent_tool_result & result, std::string &) {
            if (payload.tool_name == "blocking.tool") { entered.set_value(); release_work.wait(); }
            result.ok = true; result.content_json = R"({"status":"working"})"; return true;
        };
        common_agent_daemon_dispatcher dispatcher(std::move(controlled), 8, 1);
        common_agent_daemon_command blocking; blocking.type = common_agent_daemon_command_type::execute_tool;
        blocking.request_id = "blocked-work"; blocking.tool.emplace(); blocking.tool->tool_name = "blocking.tool";
        common_agent_daemon_operation work;
        CHECK(dispatcher.submit(blocking, work, error));
        const bool started = entered.get_future().wait_for(std::chrono::seconds(2)) == std::future_status::ready;
        if (!started) release.set_value();
        CHECK(started);
        auto ordinary = blocking; ordinary.request_id = "ordinary-work"; ordinary.tool->tool_name = "ordinary.tool";
        common_agent_daemon_operation queued;
        const bool submitted = dispatcher.submit(ordinary, queued, error);
        auto control = blocking; control.request_id = "host-control"; control.tool->tool_name = "_host.interactions";
        auto response = std::async(std::launch::async, [&] {
            common_agent_daemon_command_result result; std::string failure;
            return dispatcher.execute(control, result, failure) && result.ok;
        });
        const bool responsive = response.wait_for(std::chrono::seconds(1)) == std::future_status::ready;
        const bool ordinary_waited = !queued.ready();
        release.set_value();
        const bool succeeded = response.get();
        work.completion.wait(); if (submitted) queued.completion.wait();
        CHECK(submitted && ordinary_waited && succeeded);
        CHECK(responsive);
    }
    return 0;
}
