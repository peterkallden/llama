#pragma once

// Discovery describes existing host decisions; execution still validates them.
#include "agent/tooling/adapters/adapter-bindings.h"
#include "agent/interaction.h"

inline nlohmann::ordered_json common_development_execution_availability(
        const common_native_tool_bindings & bindings, const std::string & tool) {
    using json = nlohmann::ordered_json;
    const auto review = common_agent_operation_review_policy(bindings.operation_reviews, tool);
    std::string status = "unknown";
    if (review == common_agent_operation_review_mode::deny) status = "denied";
    else if (bindings.sandbox_backend_available == false) status = "backend_unavailable";
    else if (bindings.tool_available && !bindings.tool_available(tool)) status = "tool_unavailable";
    else if (review == common_agent_operation_review_mode::ask &&
            (!bindings.operation_review_state || !bindings.operation_review_state->supports_host_review())) status = "approval_unavailable";
    else if (bindings.tool_available && bindings.sandbox_backend_available == true)
        status = review == common_agent_operation_review_mode::ask ? "approval_required" : "allowed";
    return {{"tool", tool}, {"status", status},
        {"review_policy", review == common_agent_operation_review_mode::deny ? "deny" :
            review == common_agent_operation_review_mode::ask ? "ask" : "allow"},
        {"tool_exposed", bindings.tool_available ? json(bindings.tool_available(tool)) : json(nullptr)},
        {"backend_configured", bindings.sandbox_backend_available ? json(*bindings.sandbox_backend_available) : json(nullptr)}};
}
