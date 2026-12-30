#include "plan/plan-in-memory.h"
#include "tools/agent/daemon/agent-daemon-mcp-agent-tools.h"

#include <iostream>
#include <stdexcept>

static void check(bool value, const std::string & error) {
    if (!value) {
        throw std::runtime_error(error);
    }
}

int main() {
    try {
        daemon_options options;
        options.max_reflection_rounds   = 4;
        options.max_plan_revisions      = 4;
        options.max_research_iterations = 4;
        options.max_tool_rounds         = 20;
        agent_mcp_caller_policy caller;
        caller.caller_id    = "codex";
        caller.namespace_id = "local";
        caller.project_id   = "allowed";
        common_agent_template_library_snapshot libraries;
        common_agent_template_library_manifest library;
        library.library_id            = "methods";
        library.level                 = "project";
        library.namespace_id          = "local";
        library.project_id            = "allowed";
        library.blueprints["inspect"] = "library:fixture:blueprint:inspect";
        libraries.revisions.push_back(library);
        common_plan_state definition;
        definition.id                        = library.blueprints["inspect"];
        definition.kind                      = common_plan_kind::blueprint;
        libraries.definitions[definition.id] = definition;
        agent_daemon_mcp_command prepared, second;
        std::string              error;
        agent_mcp_json           args = {
            { "task",          "Inspect logs"    },
            { "thinking_mode", "deliberate"      },
            { "blueprint_ref", "methods:inspect" }
        };
        check(prepare_agent_daemon_mcp_command(options, caller, "delegate_task", args, prepared, error, &libraries),
              error);
        check(prepared.command.turn->request.turn.blueprint_ref == "methods:inspect", "method selection was lost");
        check(prepare_agent_daemon_mcp_command(options, caller, "delegate_task", args, second, error, &libraries),
              error);
        check(prepared.command.turn->request.turn.session_id == second.command.turn->request.turn.session_id,
              "method selection created unbounded session lanes");
        caller.project_id = "other";
        check(!prepare_agent_daemon_mcp_command(options, caller, "delegate_task", args, second, error, &libraries),
              "method crossed project scope");
        caller.project_id     = "allowed";
        args["blueprint_ref"] = "methods:invented";
        check(!prepare_agent_daemon_mcp_command(options, caller, "delegate_task", args, second, error, &libraries),
              "invented method admitted");
        args.erase("blueprint_ref");
        check(prepare_agent_daemon_mcp_command(options, caller, "delegate_task", args, second, error), error);
        check(!second.command.turn->request.turn.blueprint_ref, "ordinary delegation acquired a method override");
        common_plan_in_memory_store plans;
        check(plans.open("", error), error);
        const auto &      owner = prepared.command.turn->request.turn;
        common_plan_state plan;
        plan.id               = "method-plan";
        plan.goal             = "Inspect logs";
        plan.purpose          = "Read evidence";
        plan.success_criteria = "Report source";
        plan.namespace_id     = owner.namespace_id;
        plan.project_id       = owner.project_id;
        plan.session_id       = owner.session_id;
        plan.turn_id          = owner.turn_id;
        plan.steps.push_back({ "inspect", "Inspect", "Read logs" });
        plan.next_action = "inspect";
        check(plans.create(plan, error), error);
        common_agent_daemon_command_result outcome;
        outcome.turn_result.ok      = true;
        outcome.turn_result.plan_id = plan.id;
        agent_mcp_server_tool_result result;
        check(render_agent_daemon_mcp_result(prepared, outcome, result, error, &plans), error);
        check(result.structured_content.contains("plan") && result.structured_content["plan"].dump().size() <= 6000,
              "bounded plan projection missing");
        prepared.command.turn->request.turn.project_id = "other";
        check(render_agent_daemon_mcp_result(prepared, outcome, result, error, &plans), error);
        check(!result.structured_content.contains("plan") && result.structured_content.contains("plan_unavailable"),
              "plan projection leaked across scope");
        std::cout << "MCP method selection and plan scope passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
