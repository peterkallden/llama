#include "agent-learning-producer.h"

common_agent_generation_result agent_generate_observed(common_agent_inference & inference,
        const common_agent_generation_request & request, const std::vector<common_chat_tool> & tools,
        common_agent_tool_output_format format, const std::shared_ptr<agent_learning_producer> & producer) {
    auto result = inference.generate_result(request);
    if (producer) {
        try { producer->generation(request, result, tools, format); } catch (...) {}
    }
    return result;
}

void agent_observe_tool_execution(const std::shared_ptr<agent_learning_producer> & producer,
        const common_agent_tool_call & call, const common_tool_execution_result & result) noexcept {
    if (producer) {
        try { producer->execution(call, result); } catch (...) {}
    }
}
