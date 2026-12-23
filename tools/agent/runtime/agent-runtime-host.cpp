#include "agent-runtime-host.h"
#include "agent-learning-ingress.h"
#include "agent-learning-review.h"

namespace {

const std::vector<common_blueprint_candidate> k_empty_blueprints;
const std::vector<common_memory_hit> k_empty_memories;
const std::string k_empty_fallback_reason;

// Bind cancellation to each request rather than mutable backend/session state.
// All purposes (planner, extraction, draft, reflection) cross this boundary.
class controlled_inference final : public common_agent_inference {
public:
    controlled_inference(common_agent_inference & backend,
            common_agent_runtime_execution_control control)
        : backend(backend), control(std::move(control)) {}

    size_t context_capacity_tokens() const override { return backend.context_capacity_tokens(); }
    std::optional<size_t> count_context_text_tokens(const std::string & text) const override {
        return backend.count_context_text_tokens(text);
    }

    common_agent_generation_request bind(common_agent_generation_request request) const {
        request.options.should_stop = [control = control, prior = request.options.should_stop] {
            return control.should_stop() || (prior && prior());
        };
        return request;
    }
    bool generate(const common_agent_generation_request & request,
            common_agent_generation_result & result) override {
        return backend.generate(bind(request), result);
    }
    bool generate_batch(const std::vector<common_agent_generation_request> & requests,
            std::vector<common_agent_generation_result> & results) override {
        std::vector<common_agent_generation_request> bounded;
        bounded.reserve(requests.size());
        for (const auto & request : requests) bounded.push_back(bind(request));
        return backend.generate_batch(bounded, results);
    }
    bool score_teacher_forced_choice(const common_agent_teacher_forced_choice_request & request,
            common_agent_teacher_forced_choice_result & result) override {
        auto bounded = request;
        bounded.context = bind(request.context);
        return backend.score_teacher_forced_choice(bounded, result);
    }
    bool score_teacher_forced_choice_batch(const common_agent_teacher_forced_choice_batch_request & request,
            common_agent_teacher_forced_choice_batch_result & result) override {
        auto bounded = request;
        for (auto & choice : bounded.choices) choice.context = bind(choice.context);
        return backend.score_teacher_forced_choice_batch(bounded, result);
    }
private:
    common_agent_inference & backend;
    common_agent_runtime_execution_control control;
};

} // namespace

common_agent_runtime_host_inputs make_agent_runtime_host_chat_inputs(
        common_agent_runtime_host_build_context & context) {
    auto turn_request = context.turn_request;
    turn_request.request.enable_memory = turn_request.memory_enabled;
    turn_request.request.memories = context.memories;
    turn_request.request.available_datasets = context.tooling.available_datasets;
    turn_request.request.investigation_source_kinds = context.tooling.investigation_source_kinds;
    if (turn_request.request.prompt.empty()) {
        turn_request.request.prompt = turn_request.orchestration_config.prompt;
    }
    common_agent_scope_apply(turn_request.scope, turn_request.request);
    turn_request.generation_options.n_predict = turn_request.inference_options.n_predict;

    common_agent_runtime_host_inputs inputs{
        common_agent_runtime_host_mode::chat,
        context.memory_store,
        nullptr,
        std::move(turn_request),
        nullptr,
        nullptr,
        &context.memories,
        context.tooling,
        false,
        {},
    };
    return inputs;
}

common_agent_runtime_host_inputs make_agent_runtime_host_agent_inputs(
        common_agent_runtime_host_build_context & context,
        const common_agent_orchestration_config & orchestration_config) {
    auto turn_request = context.turn_request;
    turn_request.orchestration_config = orchestration_config;
    turn_request.request.enable_memory = turn_request.memory_enabled;
    turn_request.request.memories = context.memories;
    turn_request.request.available_datasets = context.tooling.available_datasets;
    turn_request.request.investigation_source_kinds = context.tooling.investigation_source_kinds;
    if (turn_request.request.prompt.empty()) {
        turn_request.request.prompt = turn_request.orchestration_config.prompt;
    }
    common_agent_scope_apply(turn_request.scope, turn_request.request);

    common_agent_runtime_host_inputs inputs{
        common_agent_runtime_host_mode::agent,
        context.memory_store,
        context.plan_store,
        std::move(turn_request),
        context.current_plan_id,
        context.installed_blueprint_candidates,
        &context.memories,
        context.tooling,
        false,
        {},
    };
    return inputs;
}

common_agent_runtime_host_execution make_agent_runtime_host_execution(
        common_agent_runtime_host_inputs & inputs,
        common_agent_inference & inference) {
    common_agent_runtime_host_execution execution{
        inputs.mode,
        inputs.memory_store,
        inputs.plan_store,
        inference,
        {},
        inputs.current_plan_id,
        inputs.installed_blueprint_candidates,
        inputs.memories,
        inputs.tooling,
    };
    execution.turn_request = inputs.turn_request;
    return execution;
}

bool run_agent_runtime_host_session(
        common_agent_runtime_host_inputs & inputs,
        common_agent_runtime_session & session,
        common_agent_result & result,
        std::string & error) {
    if (inputs.turn_request.runtime_config.enable_adaptation_capture &&
            inputs.turn_request.runtime_config.adaptation_config.collection_allowed)
        inputs.turn_request.inference_options.collect_execution_identity = true;
    agent_inference_backend inference_backend_kind = agent_inference_backend::cli;
    if (!parse_agent_inference_backend(inputs.turn_request.policy.agent_inference_backend, inference_backend_kind)) {
        error = "unsupported --agent-inference-backend: " + inputs.turn_request.policy.agent_inference_backend;
        return false;
    }

    const std::string & fallback_reason = inputs.turn_request.fallback_reason.empty() ? k_empty_fallback_reason : inputs.turn_request.fallback_reason;
    if (!initialize_agent_runtime_session(
            inputs.turn_request.inference_options,
            inference_backend_kind,
            inputs.turn_request.memory_enabled,
            fallback_reason,
            session,
            error)) {
        return false;
    }

    auto * inference_session = session.active_inference_session();
    if (inference_session == nullptr || !inference_session->inference) {
        error = "runtime host failed to initialize an inference context";
        return false;
    }

    auto execution = make_agent_runtime_host_execution(inputs, *inference_session->inference);
    return run_agent_runtime_host(execution, result, error);
}

bool complete_agent_runtime_host_turn(
        common_agent_runtime_host_inputs & inputs,
        common_agent_runtime_session & session,
        const common_agent_result & result,
        std::string & error) {
    if (inputs.post_run && !inputs.post_run(result, error)) {
        if (inputs.reset_session_on_completion) {
            session.reset();
        }
        return false;
    }

    if (inputs.reset_session_on_completion) {
        session.reset();
    }

    error.clear();
    return true;
}

bool run_agent_runtime_host_turn(
        common_agent_runtime_host_inputs & inputs,
        common_agent_runtime_session & session,
        common_agent_result & result,
        std::string & error) {
    if (!run_agent_runtime_host_session(inputs, session, result, error)) {
        if (inputs.reset_session_on_completion) {
            session.reset();
        }
        return false;
    }

    return complete_agent_runtime_host_turn(inputs, session, result, error);
}

bool run_agent_runtime_host(
        common_agent_runtime_host_execution & execution,
        common_agent_result & result,
        std::string & error) {
    auto runtime_config = execution.turn_request.runtime_config;
    if (!runtime_config.enable_adaptation_capture || !runtime_config.adaptation_config.collection_allowed) {
        runtime_config.generation_config.learning_producer.reset();
    } else if (runtime_config.learning_producer_factory) {
        try { runtime_config.generation_config.learning_producer = runtime_config.learning_producer_factory(execution.turn_request.request, execution.tooling); }
        catch (...) { runtime_config.generation_config.learning_producer.reset(); }
    }
    struct learning_boundary {
        std::shared_ptr<agent_learning_producer> producer;
        common_plan_store * store;
        const std::string * plan_id;
        const common_agent_result & result;
        const std::string & error;
        ~learning_boundary() {
            if (!producer || !store || !plan_id || plan_id->empty()) return;
            try {
                std::string ignored;
                auto plan = store->get(*plan_id, ignored);
                if (!plan) return;
                auto snapshot = result;
                if (snapshot.error.empty()) snapshot.error = error;
                agent_observe_learning_checkpoint(producer, *plan, &snapshot);
            } catch (...) {} // Auxiliary collection never changes the turn.
        }
    } boundary{runtime_config.generation_config.learning_producer, execution.plan_store,
        execution.current_plan_id, result, error};
    controlled_inference controlled(execution.inference, execution.turn_request.execution_control);
    if (const auto resumed = agent_resume_learning_review(execution.turn_request.request, result, error)) {
        return agent_review_learning(controlled, execution.turn_request.request, runtime_config,
            runtime_config.generation_config.learning_producer, result, *resumed, error);
    }
    auto observed = make_agent_observed_inference(controlled, runtime_config.generation_config.learning_producer);
    auto & inference = *observed;
    const bool outcome = [&]() -> bool {
        switch (execution.mode) {
            case common_agent_runtime_host_mode::agent: {
                if (execution.plan_store == nullptr) {
                    error = "agent runtime host requires a plan store";
                    return false;
                }
                if (execution.current_plan_id == nullptr) {
                    error = "agent runtime host requires a current plan id";
                    return false;
                }
                const auto & blueprints = execution.installed_blueprint_candidates ? *execution.installed_blueprint_candidates : k_empty_blueprints;
                const auto & memories = execution.memories ? *execution.memories : k_empty_memories;
                common_agent_runtime_driver_execution driver_execution{
                    execution.memory_store,
                    *execution.plan_store,
                    inference,
                    execution.turn_request.policy,
                    runtime_config,
                    execution.turn_request.orchestration_config,
                    *execution.current_plan_id,
                    execution.turn_request.scope,
                    blueprints,
                    execution.turn_request.request.policy_pack,
                    memories,
                    execution.turn_request.memory_scope,
                    execution.turn_request.memory_enabled,
                    execution.tooling,
                    {},
                    false,
                    {},
                    false,
                    execution.turn_request.request.input_resources,
                };
                driver_execution.execution_control = execution.turn_request.execution_control;
                driver_execution.research_should_stop = execution.turn_request.request.research_should_stop;
                driver_execution.research_stop_reason = execution.turn_request.request.research_stop_reason;
                driver_execution.explicit_memory_candidate = execution.turn_request.request.explicit_memory_candidate;
                driver_execution.explicit_memory_confirmed = execution.turn_request.request.explicit_memory_confirmed;
                driver_execution.require_tool_execution = execution.turn_request.request.require_tool_execution;
                driver_execution.tool_output_format = execution.turn_request.request.tool_output_format;
                driver_execution.flydelta_activation = execution.turn_request.request.flydelta_activation;
                driver_execution.flydelta_capture = execution.turn_request.request.flydelta_capture;
                driver_execution.tool_argument_bindings = execution.turn_request.request.tool_argument_bindings;
                driver_execution.resource_read_binding = execution.turn_request.request.resource_read_binding;
                driver_execution.research_draft = execution.turn_request.request.research_draft;
                driver_execution.research_workspace_seed = execution.turn_request.request.research_workspace_seed;
                driver_execution.research_progress_sink = execution.turn_request.request.research_progress_sink;
                return run_agent_runtime_driver(driver_execution, result, error);
            }

            case common_agent_runtime_host_mode::chat: {
                common_agent_chat_runtime_execution chat_execution{
                    inference,
                    execution.turn_request.request,
                    execution.turn_request.generation_options,
                    {execution.turn_request.policy.max_tool_rounds,
                        execution.turn_request.runtime_config.max_continuations,
                        execution.turn_request.runtime_config.generation_config.enable_tool_family_routing},
                    execution.tooling,
                    execution.turn_request.execution_control,
                };
                chat_execution.learning_producer = runtime_config.generation_config.learning_producer;
                return run_agent_chat_runtime(chat_execution, result, error);
            }
        }

        error = "unsupported runtime host mode";
        return false;
    }();
    return agent_review_learning(controlled, execution.turn_request.request, runtime_config,
        runtime_config.generation_config.learning_producer, result, outcome, error);
}
