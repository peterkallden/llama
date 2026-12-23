#include "agent/interaction.h"
#include "agent-runtime-resident.h"

#include "../runtime/agent-runtime-host.h"

bool common_agent_runtime_resident_host::run_turn(
        common_agent_runtime_host_inputs & inputs,
        common_agent_result & result,
        std::string & error) {
    const bool original_reset = inputs.reset_session_on_completion;
    inputs.reset_session_on_completion = false;
    const bool ok = run_agent_runtime_host_turn(inputs, runtime_session, result, error);
    inputs.reset_session_on_completion = original_reset;
    return ok;
}

void common_agent_runtime_resident_host::reset() {
    runtime_session.reset();
}

common_agent_runtime_turn_request make_agent_runtime_resident_base_turn_request(
        const common_agent_runtime_resident_request_config & config) {
    common_agent_runtime_turn_request turn_request;
    turn_request.request.prompt = config.prompt;
    turn_request.request.messages = {{"user", config.prompt}};
    turn_request.request.session_id = config.session_id;
    turn_request.request.namespace_id = config.namespace_id;
    turn_request.request.project_id = config.project_id;
    turn_request.request.policy_pack = config.policy_pack;
    turn_request.scope.namespace_id = config.namespace_id;
    turn_request.scope.session_id = config.session_id;
    turn_request.scope.project_id = config.project_id;
    turn_request.scope.memory_scope = config.memory_scope;
    turn_request.scope.plan_scope = config.plan_scope;
    turn_request.inference_options.model = config.model;
    turn_request.inference_options.mmproj = config.mmproj;
    turn_request.inference_options.n_predict = config.n_predict;
    turn_request.inference_options.n_gpu_layers = config.n_gpu_layers;
    turn_request.inference_options.fit_params = config.fit_params;
    turn_request.inference_options.n_threads = config.n_threads;
    turn_request.inference_options.context_size_tokens = config.context_size_tokens;
    turn_request.policy.agent_inference_backend = config.inference_backend;
    turn_request.orchestration_config.prompt = config.prompt;
    turn_request.generation_options.n_predict = config.n_predict;
    turn_request.generation_options.n_threads = config.n_threads;
    turn_request.request.tool_argument_bindings = config.tool_argument_bindings;
    turn_request.request.tool_output_format = config.tool_output_format;
    return turn_request;
}

common_agent_runtime_turn_request make_agent_runtime_resident_turn_request(
        const common_agent_runtime_turn_request & base_turn_request,
        const std::string & prompt,
        const std::string & turn_id,
        int n_predict_override) {
    auto turn_request = base_turn_request;
    turn_request.request.prompt = prompt;
    turn_request.request.messages = {{"user", prompt}};
    turn_request.request.turn_id = turn_id;
    turn_request.scope.turn_id = turn_id;
    turn_request.orchestration_config.prompt = prompt;
    if (n_predict_override > 0) {
        turn_request.inference_options.n_predict = n_predict_override;
        turn_request.generation_options.n_predict = n_predict_override;
    }
    return turn_request;
}

common_agent_runtime_resident_runtime_config make_agent_runtime_resident_runtime_config(
        common_memory_store & memory_store,
        common_plan_store * plan_store,
        common_agent_runtime_turn_request base_turn_request,
        std::string current_plan_id,
        std::vector<common_blueprint_candidate> installed_blueprint_candidates,
        common_agent_runtime_tooling tooling,
        std::shared_ptr<common_agent_runtime_model_residency> model_residency,
        std::string model_profile_id) {
    return {
        memory_store,
        plan_store,
        std::move(base_turn_request),
        std::move(current_plan_id),
        std::move(installed_blueprint_candidates),
        std::move(tooling),
        std::move(model_residency),
        std::move(model_profile_id),
    };
}

common_agent_runtime_resident_runtime::common_agent_runtime_resident_runtime(
        common_agent_runtime_resident_runtime_config config)
    : memory_store(config.memory_store),
      plan_store(config.plan_store),
      base_turn_request(std::move(config.base_turn_request)),
      resident_current_plan_id(std::move(config.current_plan_id)),
      installed_blueprint_candidates(std::move(config.installed_blueprint_candidates)),
      tooling(std::move(config.tooling)),
      model_residency(std::move(config.model_residency)),
      model_profile_id(std::move(config.model_profile_id)) {}

void common_agent_runtime_resident_runtime::set_tooling(common_agent_runtime_tooling next_tooling) {
    tooling = std::move(next_tooling);
}

void common_agent_runtime_resident_runtime::set_execution_control(
        common_agent_runtime_execution_control execution_control) {
    base_turn_request.execution_control = std::move(execution_control);
}

void common_agent_runtime_resident_runtime::set_graph_query(std::string query) {
    base_turn_request.orchestration_config.graph_query = std::move(query);
}

void common_agent_runtime_resident_runtime::set_policy_pack(
        std::optional<common_memory_policy_pack> policy_pack) {
    base_turn_request.request.policy_pack = std::move(policy_pack);
}

void common_agent_runtime_resident_runtime::set_flydelta_activation(
        std::shared_ptr<const common_flydelta_activation_result> activation) {
    base_turn_request.request.flydelta_activation = std::move(activation);
}

void common_agent_runtime_resident_runtime::set_turn_inputs(
        std::vector<common_agent_input_resource> input_resources,
        bool require_tool_execution,
        std::optional<common_agent_resource_read_binding> resource_read_binding,
        std::optional<common_investigation_context_binding> investigation_context) {
    base_turn_request.request.input_resources = std::move(input_resources);
    base_turn_request.request.require_tool_execution = require_tool_execution;
    base_turn_request.request.resource_read_binding = std::move(resource_read_binding);
    base_turn_request.request.investigation_context = std::move(investigation_context);
}

void set_agent_runtime_turn_research_context(common_agent_runtime_turn_request & request,
        std::optional<common_agent_research_draft_ref> draft,
        std::optional<common_agent_research_workspace> seed,
        std::function<bool(const common_agent_research_workspace &, std::string &)> progress_sink) {
    request.request.research_draft = std::move(draft);
    request.request.research_workspace_seed = std::move(seed);
    request.request.research_progress_sink = std::move(progress_sink);
}

void common_agent_runtime_resident_runtime::set_research_context(
        std::optional<common_agent_research_draft_ref> draft,
        std::optional<common_agent_research_workspace> seed,
        std::function<bool(const common_agent_research_workspace &, std::string &)> progress_sink) {
    set_agent_runtime_turn_research_context(base_turn_request, std::move(draft),
        std::move(seed), std::move(progress_sink));
}

bool common_agent_runtime_resident_runtime::prepare_model(std::string & error) {
    if (model_residency) {
        if (resident_model_handle.valid()) {
            error.clear();
            return true;
        }
        if (!model_residency->acquire(model_profile_id, resident_model_handle, error)) {
            return false;
        }
        base_turn_request.inference_options.model = resident_model_handle.selection.path;
        base_turn_request.inference_options.mmproj = resident_model_handle.selection.mmproj;
        base_turn_request.inference_options.context_size_tokens =
            resident_model_handle.selection.context_size_tokens;
        base_turn_request.policy.agent_inference_backend = resident_model_handle.selection.backend;
        base_turn_request.request.tool_output_format =
            common_agent_model_selection_effective_tool_output_format(
                resident_model_handle.selection,
                base_turn_request.request.tool_output_format);
        agent_inference_backend backend;
        if (!parse_agent_inference_backend(
                base_turn_request.policy.agent_inference_backend, backend) ||
                !initialize_agent_runtime_session_from_resident_model(
                    base_turn_request.inference_options,
                    backend,
                    resident_model_handle.model,
                    host.session(),
                    error)) {
            std::string release_error;
            model_residency->release(resident_model_handle, release_error);
            resident_model_handle = {};
            return false;
        }
        return true;
    }
    agent_inference_backend backend = agent_inference_backend::cli;
    if (!parse_agent_inference_backend(
            base_turn_request.policy.agent_inference_backend, backend)) {
        error = "unsupported inference backend: " +
            base_turn_request.policy.agent_inference_backend;
        return false;
    }
    return initialize_agent_runtime_session(
        base_turn_request.inference_options,
        backend,
        base_turn_request.memory_enabled,
        base_turn_request.fallback_reason,
        host.session(),
        error);
}

bool common_agent_runtime_resident_runtime::run_chat_prompt(
        const std::string & prompt,
        const std::string & turn_id,
        int n_predict,
        common_agent_result & result,
        std::string & error) {
    if (!prepare_model(error)) return false;
    const std::vector<common_memory_hit> memories;
    common_agent_runtime_host_build_context build_context{
        memory_store,
        nullptr,
        make_agent_runtime_resident_turn_request(base_turn_request, prompt, turn_id, n_predict),
        nullptr,
        nullptr,
        memories,
        tooling,
    };
    auto inputs = make_agent_runtime_host_chat_inputs(build_context);
    return host.run_turn(inputs, result, error);
}

bool common_agent_runtime_resident_runtime::run_agent_prompt(
        const std::string & prompt,
        const std::string & turn_id,
        int n_predict,
        common_agent_result & result,
        std::string & error,
        const std::string * original_user_prompt) {
    if (!prepare_model(error)) return false;
    if (plan_store == nullptr) {
        error = "resident agent runtime requires a plan store";
        return false;
    }

    // A resident runtime is reused across user turns, but a plan is not an
    // implicit session cursor. Start route resolution afresh; the host may
    // explicitly select a still-active plan for a continuation. In-run
    // workflow/chunk continuations keep their local plan binding unchanged.
    if (!resolve_agent_runtime_input_plan(*plan_store, base_turn_request.execution_control,
            turn_id, resident_current_plan_id, error)) return false;

    const std::vector<common_memory_hit> memories;
    common_agent_runtime_host_build_context build_context{
        memory_store,
        plan_store,
        make_agent_runtime_resident_turn_request(base_turn_request, prompt, turn_id, n_predict),
        &resident_current_plan_id,
        &installed_blueprint_candidates,
        memories,
        tooling,
    };
    if (original_user_prompt) build_context.turn_request.request.original_user_prompt = *original_user_prompt;
    auto inputs = make_agent_runtime_host_agent_inputs(build_context, build_context.turn_request.orchestration_config);
    const bool ok = host.run_turn(inputs, result, error);
    if (ok && result.plan_id) {
        std::string plan_error;
        const auto completed_plan = plan_store->get(*result.plan_id, plan_error);
        if (completed_plan && (completed_plan->status == common_plan_status::active ||
                completed_plan->status == common_plan_status::blocked)) {
            resident_current_plan_id = *result.plan_id;
        }
    }
    return ok;
}

void common_agent_runtime_resident_runtime::reset() {
    host.reset();
    if (model_residency && resident_model_handle.valid()) {
        std::string ignored;
        model_residency->release(resident_model_handle, ignored);
    }
    resident_model_handle = {};
    resident_current_plan_id.clear();
}

common_agent_inference * common_agent_runtime_resident_runtime::inference() {
    auto * session = host.session().active_inference_session();
    return session != nullptr ? session->inference.get() : nullptr;
}

common_agent_tool_output_format common_agent_runtime_resident_runtime::configured_tool_output_format() const {
    return base_turn_request.request.tool_output_format;
}

bool resolve_agent_runtime_input_plan(common_plan_store & plans, const common_agent_runtime_execution_control & control,
        const std::string & turn_id, std::string & plan_id, std::string & error) {
    plan_id.clear();
    const auto saved = control.interaction ? control.interaction->continuation() : std::nullopt;
    if (!saved) { error.clear(); return true; }
    if (!control.interaction->ready() || control.interaction->pending() || saved->turn_id != turn_id) {
        error = "Input continuation is unanswered or belongs to another turn"; return false;
    }
    if (saved->stage == common_agent_interaction_stage::learning_review) {
        const auto question = control.interaction->request(saved->question_key);
        if (!saved->plan_id.empty() || saved->plan_version != 0 || !question ||
                question->origin != common_agent_interaction_origin::native_question ||
                !control.interaction->responses(saved->question_key) ||
                saved->stage_prompt != "learning-review:" + turn_id || !control.interaction->retained(saved->stage_prompt)) {
            error = "Learning review continuation is unavailable or has an invalid question"; return false;
        }
        error.clear(); return true;
    }
    if (saved->stage == common_agent_interaction_stage::route_selection) {
        const auto question = control.interaction->request(saved->question_key);
        if (!saved->plan_id.empty() || saved->plan_version != 0 || saved->stage_prompt.empty() ||
                !question || question->origin != common_agent_interaction_origin::native_question ||
                !control.interaction->responses(saved->question_key)) {
            error = "Pre-plan input continuation has an invalid question or plan binding"; return false;
        }
        // Route selection has not created a plan. The driver resumes its saved
        // prompt/answer and performs normal route admission with the old caps.
        error.clear(); return true;
    }
    const auto plan = plans.get(saved->plan_id, error);
    if (!plan || plan->version != saved->plan_version ||
            (plan->status != common_plan_status::active && plan->status != common_plan_status::blocked)) {
        error = "Input continuation plan is unavailable, changed or terminal"; return false;
    }
    plan_id = plan->id; error.clear(); return true;
}
