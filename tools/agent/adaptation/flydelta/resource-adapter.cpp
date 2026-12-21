#include "../../daemon/agent-daemon-flydelta-internal.h"

namespace agent_daemon_flydelta_internal {

bool daemon_flydelta_parse_context(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        common_agent_generation_request & request,
        std::string & error,
        std::vector<common_chat_tool> * verification_tools) {
    json parsed;
    if (!daemon_flydelta_read_json(provider, reference, parsed, error)) return false;
    if (parsed.value("schema", "") == "flydelta-learning-context.v1") {
        if (parsed.value("capture_mode", "") != "model_generation" || !parsed.contains("chat") || !parsed["chat"].is_object()) {
            error = "Invalid recorded learning context"; return false;
        }
        parsed = parsed["chat"].get<json>();
    }
    request = {};
    if (verification_tools) verification_tools->clear();
    request.purpose = common_agent_generation_purpose::draft;
    request.options.n_predict = provider.n_predict;
    request.options.n_threads = provider.n_threads;
    if (parsed.contains("n_predict")) {
        if (!parsed["n_predict"].is_number_integer() || parsed["n_predict"].get<int>() <= 0) {
            error = "FlyDelta context n_predict must be positive";
            return false;
        }
        const int requested = parsed["n_predict"].get<int>();
        request.options.n_predict = provider.n_predict > 0 ? std::min(provider.n_predict, requested) : requested;
    }
    try {
        if (parsed.contains("messages")) {
            if (!parsed["messages"].is_array() || parsed["messages"].empty()) {
                error = "FlyDelta context messages must be a non-empty array";
                return false;
            }
            request.messages = common_chat_msgs_parse_oaicompat(
                common_json::parse(parsed["messages"].dump()));
        } else if (parsed.contains("prompt") && parsed["prompt"].is_string() &&
                !parsed["prompt"].get<std::string>().empty()) {
            request.messages = {{"user", parsed["prompt"].get<std::string>()}};
        } else {
            error = "FlyDelta context requires messages or prompt";
            return false;
        }
    } catch (const std::exception & exception) {
        error = std::string("FlyDelta context messages are invalid: ") + exception.what();
        return false;
    }

    // Context resources cross the daemon/resource seam as model-facing
    // contracts.  Keep the same native tool representation used by the
    // ordinary agent path instead of asking a model to reconstruct a tool
    // schema from prose.  Accept the OpenAI-compatible shape emitted by the
    // catalog/provider and retain the optional result contract for host-side
    // consumers.
    if (parsed.contains("tools") && parsed.contains("model_tools")) {
        error = "FlyDelta context must not mix native tools and verification-only model_tools";
        return false;
    }
    if (parsed.contains("tools") || parsed.contains("model_tools")) {
        const auto & tools = parsed.contains("tools") ? parsed.at("tools") : parsed.at("model_tools");
        if (!tools.is_array() || tools.empty() || tools.size() > 128) {
            error = "FlyDelta context tools must be a bounded non-empty array";
            return false;
        }
        std::set<std::string> names;
        try {
            for (const auto & item : tools) {
                if (!item.is_object()) {
                    error = "FlyDelta context tool must be an object";
                    return false;
                }
                const auto * function = &item;
                if (item.value("type", "") == "function") {
                    if (!item.contains("function") || !item.at("function").is_object()) {
                        error = "FlyDelta context function tool is missing function object";
                        return false;
                    }
                    function = &item.at("function");
                }
                if (!function->contains("name") || !function->at("name").is_string()) {
                    error = "FlyDelta context tool is missing a string name";
                    return false;
                }
                const std::string name = function->at("name").get<std::string>();
                if (name.empty() || name.size() > 256 || !names.insert(name).second) {
                    error = "FlyDelta context tool name is empty, too long, or duplicated";
                    return false;
                }
                common_chat_tool tool;
                tool.name = name;
                if (function->contains("description")) {
                    if (!function->at("description").is_string()) {
                        error = "FlyDelta context tool description must be a string";
                        return false;
                    }
                    tool.description = function->at("description").get<std::string>();
                }
                const auto parameters = function->contains("parameters")
                    ? function->at("parameters") : json::object();
                if (parameters.is_string()) {
                    tool.parameters = parameters.get<std::string>();
                    if (json::parse(tool.parameters, nullptr, false).is_discarded()) {
                        error = "FlyDelta context tool parameters are not valid JSON";
                        return false;
                    }
                } else if (parameters.is_object()) {
                    tool.parameters = parameters.dump();
                } else {
                    error = "FlyDelta context tool parameters must be an object or JSON string";
                    return false;
                }
                if (function->contains("result_schema")) {
                    const auto & result_schema = function->at("result_schema");
                    if (result_schema.is_string()) {
                        tool.result_schema = result_schema.get<std::string>();
                        if (json::parse(tool.result_schema, nullptr, false).is_discarded()) {
                            error = "FlyDelta context tool result_schema is not valid JSON";
                            return false;
                        }
                    } else if (result_schema.is_object()) {
                        tool.result_schema = result_schema.dump();
                    } else {
                        error = "FlyDelta context tool result_schema must be an object or JSON string";
                        return false;
                    }
                }
                request.tools.push_back(std::move(tool));
            }
        } catch (const std::exception & exception) {
            error = std::string("FlyDelta context tools are invalid: ") + exception.what();
            return false;
        }
    }
    if (verification_tools) *verification_tools = request.tools;
    // Textual contracts already carry their rendered tool view in messages.
    // Retain schemas for verification without forcing a native tool grammar.
    if (parsed.contains("model_tools")) request.tools.clear();
    if (parsed.contains("tool_choice")) {
        if (!parsed.at("tool_choice").is_string()) {
            error = "FlyDelta context tool_choice must be a string";
            return false;
        }
        try {
            request.tool_choice = common_chat_tool_choice_parse_oaicompat(
                parsed.at("tool_choice").get<std::string>());
        } catch (const std::exception & exception) {
            error = std::string("FlyDelta context tool_choice is invalid: ") + exception.what();
            return false;
        }
    }
    if (parsed.contains("json_schema")) {
        if (parsed.at("json_schema").is_string()) {
            request.json_schema = parsed.at("json_schema").get<std::string>();
        } else if (parsed.at("json_schema").is_object()) {
            request.json_schema = parsed.at("json_schema").dump();
        } else {
            error = "FlyDelta context json_schema must be an object or JSON string";
            return false;
        }
        if (json::parse(request.json_schema, nullptr, false).is_discarded()) {
            error = "FlyDelta context json_schema is not valid JSON";
            return false;
        }
    }
    if (parsed.contains("grammar")) {
        if (!parsed["grammar"].is_string() || parsed["grammar"].get<std::string>().size() > 1024U*1024U) {
            error = "Invalid recorded context grammar"; return false;
        }
        request.grammar = parsed["grammar"].get<std::string>();
    }
    if (!request.tools.empty() && request.tool_choice == COMMON_CHAT_TOOL_CHOICE_NONE) {
        error = "FlyDelta context tools require an explicit non-none tool_choice";
        return false;
    }
    return true;
}

bool daemon_flydelta_parse_directions(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        std::vector<common_flydelta_basis_direction> & directions,
        std::string & error) {
    {
        std::lock_guard<std::mutex> lock(provider.factorized_direction_mutex);
        const auto found = provider.factorized_directions.find(reference);
        if (found != provider.factorized_directions.end()) {
            const auto & material = found->second;
            if (!material.basis || material.basis->vectors.size() != material.normalized_coefficients.size()) {
                error = "FlyDelta factorized diagnostic direction has invalid shape";
                return false;
            }
            if (!common_flydelta_low_rank_basis_validate(*material.basis, 16, error)) return false;
            for (const auto coefficient : material.normalized_coefficients) {
                if (!std::isfinite(coefficient)) {
                    error = "FlyDelta factorized diagnostic coefficients are not finite";
                    return false;
                }
            }
            common_flydelta_basis_direction direction;
            direction.layer_index = material.basis->layer_index;
            direction.values.assign(material.basis->dimension, 0.0f);
            for (size_t rank = 0; rank < material.basis->vectors.size(); ++rank) {
                for (size_t i = 0; i < direction.values.size(); ++i) {
                    direction.values[i] += material.basis->vectors[rank][i] * material.normalized_coefficients[rank];
                }
            }
            directions = {std::move(direction)};
            return true;
        }
    }
    {
        std::lock_guard<std::mutex> lock(provider.composed_direction_mutex);
        const auto composed = provider.composed_directions.find(reference);
        if (composed != provider.composed_directions.end()) {
            directions = composed->second;
            if (directions.empty() || directions.size() > 64) {
                error = "FlyDelta composed intervention is invalid";
                return false;
            }
            return true;
        }
    }
    json parsed;
    if (!daemon_flydelta_read_json(provider, reference, parsed, error)) return false;
    if (parsed.value("kind", "") == "flydelta") {
        common_flydelta_artifact artifact;
        if (!common_flydelta_artifact_from_json(
                parsed.dump(), 1U << 20, 4U * 1024U * 1024U, artifact, error) ||
                artifact.model_n_embd != provider.model_n_embd ||
                artifact.model_n_layers != provider.model_n_layers) {
            if (error.empty()) error = "FlyDelta artifact is incompatible with the resident model";
            return false;
        }
        directions.clear();
        directions.reserve(artifact.steering_basis.size());
        std::set<uint32_t> layers;
        for (const auto & source : artifact.steering_basis) {
            common_flydelta_basis_direction direction;
            direction.layer_index = source.layer_index;
            direction.values = source.values;
            if (direction.layer_index < 1 ||
                    static_cast<size_t>(direction.layer_index) >= provider.model_n_layers ||
                    direction.values.size() != provider.model_n_embd ||
                    !layers.insert(static_cast<uint32_t>(direction.layer_index)).second) {
                error = "FlyDelta artifact direction is incompatible with the resident model";
                return false;
            }
            double squared = 0.0;
            for (const float value : direction.values) {
                if (!std::isfinite(value)) {
                    error = "FlyDelta artifact direction contains a non-finite value";
                    return false;
                }
                squared += static_cast<double>(value) * value;
            }
            if (!std::isfinite(squared) || squared <= 0.0) {
                error = "FlyDelta artifact direction has zero norm";
                return false;
            }
            const float inverse_norm = static_cast<float>(1.0 / std::sqrt(squared));
            for (float & value : direction.values) value *= inverse_norm;
            directions.push_back(std::move(direction));
        }
        if (directions.empty() || directions.size() > 64) {
            error = "FlyDelta artifact has no bounded steering basis";
            return false;
        }
        return true;
    }
    if (!parsed.contains("directions") || !parsed["directions"].is_array() ||
            parsed["directions"].empty() || parsed["directions"].size() > 64) {
        error = "FlyDelta intervention requires a bounded directions array";
        return false;
    }
    // Ordinary interventions have one direction per layer.  A typed paired
    // prefer/avoid composition is the one deliberate exception: its two
    // components share a layer and are summed by the activation composer.
    const bool allow_duplicate_layers =
        parsed.value("allow_duplicate_layers", false) &&
        parsed.value("composition_kind", "") == "paired_prefer_avoid";
    directions.clear();
    directions.reserve(parsed["directions"].size());
    std::set<uint32_t> layers;
    try {
        for (const auto & item : parsed["directions"]) {
            if (!item.is_object() || !item.contains("layer_index") ||
                    !item["layer_index"].is_number_unsigned() ||
                    (!item.contains("values") && !item.contains("sparse_values"))) {
                error = "FlyDelta intervention direction is malformed";
                return false;
            }
            common_flydelta_basis_direction direction;
            direction.layer_index = static_cast<int32_t>(item["layer_index"].get<uint32_t>());
            if (item.contains("values")) {
                if (!item["values"].is_array()) {
                    error = "FlyDelta intervention direction values must be an array";
                    return false;
                }
                direction.values = item["values"].get<std::vector<float>>();
            } else {
                if (!item["sparse_values"].is_array() || item["sparse_values"].empty() ||
                        item["sparse_values"].size() > provider.model_n_embd) {
                    error = "FlyDelta sparse intervention direction is malformed";
                    return false;
                }
                direction.values.assign(provider.model_n_embd, 0.0f);
                std::set<size_t> indices;
                for (const auto & entry : item["sparse_values"]) {
                    if (!entry.is_object() || !entry.contains("index") ||
                            !entry["index"].is_number_unsigned() || !entry.contains("value") ||
                            !entry["value"].is_number()) {
                        error = "FlyDelta sparse intervention entry is malformed";
                        return false;
                    }
                    const auto index = entry["index"].get<size_t>();
                    const auto value = entry["value"].get<float>();
                    if (index >= provider.model_n_embd || !std::isfinite(value) ||
                            !indices.insert(index).second) {
                        error = "FlyDelta sparse intervention entry is invalid";
                        return false;
                    }
                    direction.values[index] = value;
                }
            }
            if (direction.layer_index < 1 ||
                    static_cast<size_t>(direction.layer_index) >= provider.model_n_layers ||
                    direction.values.size() != provider.model_n_embd ||
                    (!allow_duplicate_layers &&
                        !layers.insert(static_cast<uint32_t>(direction.layer_index)).second)) {
                error = "FlyDelta intervention direction is incompatible with the resident model";
                return false;
            }
            double squared = 0.0;
            for (const float value : direction.values) {
                if (!std::isfinite(value)) {
                    error = "FlyDelta intervention direction contains a non-finite value";
                    return false;
                }
                squared += static_cast<double>(value) * value;
            }
            if (!std::isfinite(squared) || squared <= 0.0) {
                error = "FlyDelta intervention direction has zero norm";
                return false;
            }
            const float inverse_norm = static_cast<float>(1.0 / std::sqrt(squared));
            for (float & value : direction.values) value *= inverse_norm;
            directions.push_back(std::move(direction));
        }
    } catch (const std::exception & exception) {
        error = std::string("FlyDelta intervention direction values are invalid: ") + exception.what();
        return false;
    }
    return true;
}

bool daemon_flydelta_parse_behavior_delta(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        common_flydelta_behavior_delta & delta,
        common_flydelta_intervention_credit & credit,
        std::string & error) {
    json value;
    if (!daemon_flydelta_read_json(provider, reference, value, error)) return false;
    try {
        if (value.value("kind", "") != "flydelta_behavior_delta" ||
                !value.contains("values") || !value["values"].is_array() ||
                !value.contains("credit") || !value["credit"].is_object()) {
            error = "FlyDelta behavior-delta resource is missing typed delta or credit material";
            return false;
        }
        delta = {};
        delta.id = value.value("id", reference);
        delta.behavior_key = value.value("behavior_key", "");
        delta.capture_manifest_id = value.value("capture_manifest_id", "");
        delta.host_evidence_ref = value.value("host_evidence_ref", "");
        delta.scope_fingerprint = value.value("scope_fingerprint", "");
        delta.tokenizer_fingerprint = value.value("tokenizer_fingerprint", "");
        delta.template_fingerprint = value.value("template_fingerprint", "");
        delta.generation_semantics_fingerprint = value.value("generation_semantics_fingerprint", "");
        delta.model_profile_fingerprint = value.value("model_profile_fingerprint", "");
        delta.execution_context_fingerprint = value.value("execution_context_fingerprint", "");
        delta.capture_layout_revision = value.value("capture_layout_revision", "");
        delta.layer_index = value.value("layer_index", -1);
        delta.values = value.at("values").get<std::vector<float>>();
        const auto source = value.value("source", "tool_repair");
        if (source == "tool_repair") delta.source = common_adaptation_evidence_source::tool_repair;
        else if (source == "procedure_blueprint") delta.source = common_adaptation_evidence_source::procedure_blueprint;
        else if (source == "user_correction") delta.source = common_adaptation_evidence_source::user_correction;
        else if (source == "user_taught_concept") delta.source = common_adaptation_evidence_source::user_taught_concept;
        else if (source == "semi_oracle_preference") delta.source = common_adaptation_evidence_source::semi_oracle_preference;
        else {
            error = "FlyDelta behavior-delta source is unsupported";
            return false;
        }
        credit = {};
        const auto & credit_json = value.at("credit");
        credit.experiment_id = credit_json.value("experiment_id", "");
        credit.candidate_id = credit_json.value("candidate_id", "");
        credit.fixture_id = credit_json.value("fixture_id", "");
        credit.quality_delta = credit_json.value("quality_delta", 0.0f);
        credit.eligible_for_learning = credit_json.value("eligible_for_learning", false);
        const auto outcome = credit_json.value("outcome", "unknown");
        if (outcome == "helped") credit.outcome = common_flydelta_counterfactual_outcome::helped;
        else if (outcome == "neutral") credit.outcome = common_flydelta_counterfactual_outcome::neutral;
        else if (outcome == "harmed") credit.outcome = common_flydelta_counterfactual_outcome::harmed;
        else if (outcome == "unknown") credit.outcome = common_flydelta_counterfactual_outcome::unknown;
        else {
            error = "FlyDelta behavior-delta credit outcome is invalid";
            return false;
        }
    } catch (const std::exception & exception) {
        error = std::string("FlyDelta behavior-delta resource is malformed: ") + exception.what();
        return false;
    }
    return common_flydelta_behavior_delta_validate(
        delta, provider.model_n_embd, 4U * 1024U * 1024U, error) &&
        common_flydelta_intervention_credit_validate(credit, error);
}

bool daemon_flydelta_put_json_resource(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & name,
        const std::string & purpose,
        const std::string & parent_uri,
        const std::string & text,
        std::string & reference,
        std::string & error) {
    error.clear();
    if (!provider || provider->resources == nullptr || name.empty() || purpose.empty() ||
            text.empty() || text.size() > 16U * 1024U * 1024U) {
        error = "FlyDelta resource persistence request is invalid";
        return false;
    }
    agent_resource_put_request request;
    request.name = name;
    request.description = "Durable FlyDelta runtime material";
    request.mime_type = "application/json";
    request.text = text;
    request.scope = common_runtime_resource_scope::session;
    request.namespace_id = provider->authority.namespace_id;
    request.session_id = provider->authority.session_id;
    request.project_id = provider->authority.project_id;
    request.source_provider = "flydelta";
    request.source_tool = purpose;
    request.created_at = std::time(nullptr);
    request.metadata.purpose = purpose;
    request.metadata.content_summary = "Opaque FlyDelta material for bounded worker resume.";
    // This reference identifies the generating arm or material, not a byte
    // range in a parent resource.
    request.metadata.source_provider = "flydelta";
    request.metadata.source_operation = purpose;
    request.metadata.source_request_json = json{{"source_ref", parent_uri}}.dump();
    agent_resource_descriptor descriptor;
    if (!provider->resources->put_text(request, descriptor, error) || descriptor.uri.empty()) {
        if (error.empty()) error = "FlyDelta resource store returned no URI";
        return false;
    }
    reference = descriptor.uri;
    return true;
}

bool daemon_flydelta_capture_layer(
        const common_flydelta_hidden_state_capture & capture,
        int32_t layer_index,
        std::vector<float> & values,
        std::string & error) {
    error.clear();
    const auto it = std::find(capture.layer_indices.begin(), capture.layer_indices.end(),
        static_cast<uint32_t>(layer_index));
    if (it == capture.layer_indices.end() || capture.n_embd == 0) {
        error = "FlyDelta concept capture does not contain the requested layer";
        return false;
    }
    const size_t offset = static_cast<size_t>(std::distance(capture.layer_indices.begin(), it)) *
        capture.n_embd;
    if (offset > capture.values.size() || capture.n_embd > capture.values.size() - offset) {
        error = "FlyDelta concept capture has an incomplete layer row";
        return false;
    }
    values.assign(capture.values.begin() + static_cast<std::ptrdiff_t>(offset),
        capture.values.begin() + static_cast<std::ptrdiff_t>(offset + capture.n_embd));
    return true;
}

// Resolve the latest localized search surface for concept capture. The
// relation supplies WHAT, while the persisted search/augmentation state
// supplies WHERE. If that state cannot identify one anchor, fail closed
// rather than silently reverting to a relation/default layer.
bool daemon_flydelta_resolve_concept_target(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        daemon_flydelta_concept_target & target,
        std::string & error) {
    error.clear();
    target = {};
    if (!provider) {
        error = "FlyDelta concept target has no resource provider";
        return false;
    }
    if (!job.concept_localization.layers.empty() && !provider->resolve_bootstrap_zoom_state_for_job) {
        error = "FlyDelta localization requires a scope-aware Bootstrap origin resolver";
        return false;
    }

    common_flydelta_representation_augmentation_state augmentation;
    bool has_augmentation = false;
    if (!job.representation_augmentation_state_ref.empty()) {
        const bool resolved = provider->resolve_representation_augmentation_state_for_job
            ? provider->resolve_representation_augmentation_state_for_job(
                job, job.representation_augmentation_state_ref, augmentation, error)
            : provider->resolve_representation_augmentation_state &&
                provider->resolve_representation_augmentation_state(
                    job.representation_augmentation_state_ref, augmentation, error);
        if (!resolved) {
            if (error.empty()) error = "FlyDelta concept target augmentation state is unavailable";
            return false;
        }
        has_augmentation = true;
        target.local_layers = augmentation.selected_region;
        target.parent_surface_ref = augmentation.parent_search_state_ref;
        target.parent_surface_revision = augmentation.parent_surface_revision;
        target.parent_evidence_rank = augmentation.parent_evidence_rank;
    }

    const auto apply_orchestration = [&](const std::string & reference) {
        if (reference.empty() ||
                (!provider->resolve_search_orchestration_state_for_job &&
                 !provider->resolve_search_orchestration_state)) return false;
        common_flydelta_experiment_plan plan;
        common_flydelta_utility_history history;
        std::string resolve_error;
        const bool resolved = provider->resolve_search_orchestration_state_for_job
            ? provider->resolve_search_orchestration_state_for_job(
                job, reference, plan, history, resolve_error)
            : provider->resolve_search_orchestration_state(
                reference, plan, history, resolve_error);
        if (!resolved) return false;
        target.layer_index = static_cast<int32_t>(
            plan.continuation.region.anchor_layer_index);
        target.local_layers = plan.continuation.region.layer_indices;
        target.parent_surface_ref = reference;
        return target.layer_index > 0;
    };
    const auto apply_bootstrap = [&](const std::string & reference) {
        if (reference.empty() ||
                (!provider->resolve_bootstrap_zoom_state_for_job &&
                 !provider->resolve_bootstrap_zoom_state)) return false;
        common_flydelta_bootstrap_zoom_state state;
        std::string resolve_error;
        const bool resolved = provider->resolve_bootstrap_zoom_state_for_job
            ? provider->resolve_bootstrap_zoom_state_for_job(
                job, reference, state, resolve_error)
            : provider->resolve_bootstrap_zoom_state(reference, state, resolve_error);
        if (!resolved) return false;
        if (!job.concept_localization.layers.empty() &&
                (state.behavior_key != job.seed.behavior_key ||
                 state.model_profile_fingerprint != job.seed.model_profile_fingerprint ||
                 state.capture_layout_revision != provider->capture_layout_revision)) return false;
        target.layer_index = static_cast<int32_t>(state.anchor_layer);
        target.local_layers = state.local_layers;
        target.parent_surface_ref = reference;
        target.parent_surface_revision = state.surface_revision;
        target.parent_evidence_rank = state.evidence_rank;
        return target.layer_index > 0;
    };

    // The augmentation state's parent is the most localized explicit search
    // reference. Prefer it over the job envelope, then use the BootstrapZoom
    // ref carried through the same queued lineage.
    const bool localization = !job.concept_localization.layers.empty();
    const std::string parent_search_ref = localization ? job.concept_localization.origin_state_ref
        : has_augmentation ? augmentation.parent_search_state_ref : job.search_state_ref;
    // A challenge requires a typed Bootstrap state with checkable model,
    // behavior and capture-layout identity. An orchestration-only pointer
    // does not itself carry those fields.
    bool resolved = localization ? apply_bootstrap(parent_search_ref) : apply_orchestration(parent_search_ref);
    if (!resolved && !localization && parent_search_ref != job.bootstrap_zoom_state_ref) {
        resolved = apply_bootstrap(parent_search_ref);
    }
    if (!resolved && !localization) resolved = apply_orchestration(job.search_state_ref);
    if (!resolved && !localization) resolved = apply_bootstrap(job.bootstrap_zoom_state_ref);

    // A one-layer selected region is already an unambiguous localized
    // surface. Multi-layer regions require their parent state so we do not
    // invent an anchor by choosing an arbitrary member.
    if (!resolved && !localization && has_augmentation && augmentation.selected_region.size() == 1) {
        target.layer_index = static_cast<int32_t>(augmentation.selected_region.front());
        target.local_layers = augmentation.selected_region;
        resolved = true;
    }
    if (!resolved || target.layer_index <= 0 ||
            static_cast<size_t>(target.layer_index) >= provider->model_n_layers) {
        error = "FlyDelta concept capture requires a persisted localized anchor layer";
        return false;
    }
    if (!target.local_layers.empty() &&
            std::find(target.local_layers.begin(), target.local_layers.end(),
                static_cast<uint32_t>(target.layer_index)) == target.local_layers.end()) {
        error = "FlyDelta concept target anchor is outside its localized region";
        return false;
    }
    return true;
}

bool daemon_flydelta_persist_capture(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & arm_id,
        const std::shared_ptr<const common_flydelta_hidden_state_capture> & capture,
        std::string & reference,
        std::string & error) {
    if (!capture || !capture->captured) {
        error = "FlyDelta cannot persist an empty hidden-state capture";
        return false;
    }
    return daemon_flydelta_put_json_resource(
        provider,
        "flydelta-capture-" + hash_sha256_hex(arm_id.data(), arm_id.size()).substr(0, 24) + ".json",
        "flydelta_hidden_state_capture",
        arm_id,
        daemon_flydelta_capture_json(*capture).dump(),
        reference,
        error);
}

bool daemon_flydelta_persist_concept_trajectory(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const daemon_flydelta_concept_relation_material & material,
        const std::string & group_ref,
        const std::string & job_id,
        const std::string & baseline_capture_ref,
        const std::string & conditioned_capture_ref,
        const std::string & control_capture_ref,
        const common_flydelta_hidden_state_capture & baseline,
        const common_flydelta_hidden_state_capture & conditioned,
        const common_flydelta_hidden_state_capture & control,
        bool conditioned_host_verified,
        bool negative_host_verified,
        const std::string & negative_violation_kind,
        const std::vector<std::string> & negative_violation_dimensions,
        std::string & trajectory_ref,
        std::string & error) {
    if (!material.capture_set_ref.empty()) {
        if (!common_flydelta_teaching_material_identity_validate(material.capture_identity, error) ||
                material.capture_identity.model_profile_fingerprint != provider->model_profile_fingerprint ||
                material.capture_identity.capture_layout_revision != provider->capture_layout_revision) {
            if (error.empty()) error = "FlyDelta localization material identity is incompatible";
            return false;
        }
        for (const auto * capture : {&baseline, &conditioned, &control}) {
            if (!common_flydelta_hidden_state_capture_validate(*capture, 4U * 1024U * 1024U, error) ||
                    !capture->captured || capture->n_embd != provider->model_n_embd ||
                    capture->model_profile_fingerprint != provider->model_profile_fingerprint ||
                    capture->capture_layout_revision != provider->capture_layout_revision ||
                    capture->position != common_flydelta_capture_position::generation_boundary) {
                if (error.empty()) error = "FlyDelta localization capture identity or boundary is incompatible";
                return false;
            }
        }
    }
    std::vector<float> baseline_values;
    std::vector<float> conditioned_values;
    std::vector<float> control_values;
    if (!daemon_flydelta_capture_layer(baseline, material.layer_index, baseline_values, error) ||
            !daemon_flydelta_capture_layer(conditioned, material.layer_index, conditioned_values, error) ||
            !daemon_flydelta_capture_layer(control, material.layer_index, control_values, error)) {
        return false;
    }
    const auto & relation = material.relation;
    const std::string trajectory_identity = job_id + "\n" + relation.id +
        (material.capture_set_ref.empty() ? std::string{} :
            "\n" + material.capture_set_ref + "\nlayer:" + std::to_string(material.layer_index) +
            "\nrelation:" + material.relation_resource_ref);
    const std::string trajectory_id = "flydelta://trajectory/" +
        hash_sha256_hex(trajectory_identity.data(), trajectory_identity.size()).substr(0, 32);
    json payload = {
        {"kind", "flydelta_concept_trajectory"},
        {"schema_version", 1},
        {"id", trajectory_id},
        {"group_ref", group_ref},
        {"fixture_ref", relation.verifier_ref},
        {"semantic_anchor", material.semantic_anchor},
        {"layer_index", material.layer_index},
        {"baseline_capture_ref", baseline_capture_ref},
        {"conditioned_capture_ref", conditioned_capture_ref},
        {"control_capture_ref", control_capture_ref},
        {"baseline", baseline_values},
        {"conditioned", conditioned_values},
        {"control", control_values},
        {"aligned", true},
        {"conditioned_host_verified", conditioned_host_verified},
        {"teaching_key", relation.teaching_key},
        {"concept_key", relation.teaching_key},
        {"extraction_id", "flydelta://extraction/" + relation.teaching_key},
        {"behavior_key", relation.behavior_key},
        {"source", common_adaptation_evidence_source_name(relation.source)},
        {"source_ref", material.capture_set_ref.empty() ? relation.id : material.relation_resource_ref},
        {"source_relation_id", relation.id},
        {"grounding_ref", relation.contrast_ref},
        {"verifier_ref", relation.verifier_ref},
        {"model_profile_fingerprint", provider->model_profile_fingerprint},
        {"model_n_embd", provider->model_n_embd},
        {"model_n_layers", provider->model_n_layers},
        {"tokenizer_fingerprint", material.capture_set_ref.empty()
            ? provider->model_profile_fingerprint + ":tokenizer" : material.capture_identity.tokenizer_fingerprint},
        {"template_fingerprint", material.capture_set_ref.empty()
            ? provider->model_profile_fingerprint + ":template" : material.capture_identity.template_fingerprint},
        {"execution_context_fingerprint", material.capture_identity.execution_context_fingerprint},
        {"verifier_revision", material.capture_identity.verifier_revision},
        {"capture_layout_revision", provider->capture_layout_revision},
        {"scope_fingerprint", material.capture_set_ref.empty()
            ? relation.scope.namespace_id + ":" + relation.scope.session_id : material.capture_identity.scope_fingerprint},
        {"parent_surface_ref", material.parent_surface_ref},
        {"parent_surface_revision", material.parent_surface_revision},
        {"parent_evidence_rank", material.parent_evidence_rank},
        {"capture_set_ref", material.capture_set_ref},
    };
    if (negative_host_verified) {
        payload["negative_capture_ref"] = baseline_capture_ref;
        payload["negative_execution_ref"] = relation.baseline_ref;
        payload["negative"] = baseline_values;
        payload["negative_host_verified"] = true;
        payload["negative_violation_kind"] = negative_violation_kind;
        payload["negative_violation_dimensions"] = negative_violation_dimensions;
    }
    return daemon_flydelta_put_json_resource(
        provider,
        "flydelta-concept-trajectory-" + hash_sha256_hex(trajectory_id.data(), trajectory_id.size()).substr(0, 24) + ".json",
        "flydelta_concept_trajectory",
        relation.id,
        payload.dump(),
        trajectory_ref,
        error);
}

bool daemon_flydelta_register_composed_directions(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & source_ref,
        std::vector<common_flydelta_basis_direction> directions,
        const std::string & derivation,
        std::string & reference,
        std::string & error, const json & localization, const json & synthesis) {
    error.clear();
    const std::string parent_ref = source_ref; // output may alias the source argument
    if (directions.empty() || directions.size() > 64 || derivation.empty()) {
        error = "FlyDelta composed direction artifact is invalid";
        return false;
    }
    json serialized = {
        {"directions", json::array()},
        {"derivation", derivation},
    };
    if (!localization.empty()) serialized["localization"] = localization;
    if (!synthesis.empty()) serialized["synthesis"] = synthesis;
    if (derivation == "flydelta:paired-concept-graft") {
        serialized["composition_kind"] = "paired_prefer_avoid";
        serialized["allow_duplicate_layers"] = true;
    }
    std::string identity = parent_ref + "\n" + derivation;
    for (const auto & direction : directions) {
        if (direction.layer_index < 1 || direction.values.size() != provider->model_n_embd) {
            error = "FlyDelta composed direction artifact has an invalid layer or dimension";
            return false;
        }
        serialized["directions"].push_back({
            {"layer_index", static_cast<uint32_t>(direction.layer_index)},
            {"values", direction.values},
        });
    }
    if (!synthesis.empty()) {
        const auto direction_bytes = serialized["directions"].dump();
        serialized["synthesis"]["direction_fingerprint"] = "sha256:" +
            hash_sha256_hex(direction_bytes.data(), direction_bytes.size());
        serialized["synthesis"]["source_ref"] = parent_ref;
    }
    identity += "\n" + serialized.dump();
    reference = "flydelta://runtime/composed/" +
        hash_sha256_hex(identity.data(), identity.size()).substr(0, 32);
    if (provider->resources != nullptr) {
        agent_resource_put_request request;
        request.name = "flydelta-composed-" +
            hash_sha256_hex(identity.data(), identity.size()).substr(0, 16) + ".json";
        request.description = "Durable composed FlyDelta intervention direction";
        request.mime_type = "application/json";
        request.text = serialized.dump();
        request.scope = common_runtime_resource_scope::session;
        request.namespace_id = provider->authority.namespace_id;
        request.project_id = provider->authority.project_id;
        request.session_id = provider->authority.session_id;
        request.source_provider = "flydelta";
        request.source_tool = "compose-direction";
        request.created_at = std::time(nullptr);
        request.metadata.purpose = "flydelta_composed_direction";
        request.metadata.content_summary =
            "Durable normalized composed FlyDelta direction for a resumed bounded slice.";
        request.metadata.processing_cache_key = reference;
        request.metadata.source_provider = "flydelta";
        request.metadata.source_operation = derivation;
        request.metadata.source_request_json = json{{"source_ref", parent_ref}}.dump();
        agent_resource_descriptor descriptor;
        if (!provider->resources->put_text(request, descriptor, error)) return false;
        if (descriptor.uri.empty()) {
            error = "FlyDelta composed direction resource has no URI";
            return false;
        }
        reference = descriptor.uri;
    }
    {
        std::lock_guard<std::mutex> lock(provider->composed_direction_mutex);
        provider->composed_directions[reference] = std::move(directions);
    }
    return true;
}

bool daemon_flydelta_resolve_concept_layer_family(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_basis_direction> & directions,
        uint32_t & origin_layer, std::string & error) {
    error.clear();
    origin_layer = 0;
    directions.clear();
    if (!provider || !common_flydelta_concept_localization_request_validate(job.concept_localization, error) ||
            job.concept_localization.layers.empty()) {
        if (error.empty()) error = "FlyDelta layer family has no authorized localization request";
        return false;
    }
    json artifact;
    if (!daemon_flydelta_read_json(*provider, job.seed.candidate_ref, artifact, error)) return false;
    try {
        const auto & localization = artifact.at("localization");
        if (artifact.value("derivation", "") != "flydelta:concept-relocalization" ||
                localization.value("schema_version", 0) != 1 ||
                localization.value("domain", "") != "multi_layer" ||
                !localization.value("experimental_only", false) ||
                localization.value("capture_set_ref", "") != job.concept_localization.capture_set_ref ||
                localization.value("material_key", "") != common_flydelta_concept_localization_material_key(job) ||
                localization.value("origin_state_ref", "") != job.concept_localization.origin_state_ref ||
                localization.value("origin_direction_ref", "") != job.concept_localization.origin_direction_ref ||
                localization.value("material_group_ref", "") != job.teaching_material_group_ref ||
                localization.value("baseline_ref", "") != job.seed.baseline_ref ||
                localization.value("model_profile_fingerprint", "") != job.seed.model_profile_fingerprint ||
                localization.value("model_n_embd", size_t{0}) != provider->model_n_embd ||
                localization.value("model_n_layers", size_t{0}) != provider->model_n_layers ||
                localization.value("tokenizer_fingerprint", "") != job.seed.tokenizer_fingerprint ||
                localization.value("template_fingerprint", "") != job.seed.template_fingerprint ||
                localization.value("execution_context_fingerprint", "") != job.seed.execution_context_fingerprint ||
                localization.value("capture_layout_revision", "") != provider->capture_layout_revision ||
                localization.at("authorized_layers").get<std::vector<uint32_t>>() != job.concept_localization.layers) {
            error = "FlyDelta layer-family artifact is incompatible with its localization request";
            return false;
        }
        json assessment;
        if (!daemon_flydelta_read_json(*provider, localization.at("assessment_ref").get<std::string>(), assessment, error)) return false;
        if (assessment.value("kind", "") != "flydelta_concept_localization_scan" ||
                assessment.value("capture_set_ref", "") != job.concept_localization.capture_set_ref ||
                assessment.value("material_key", "") != common_flydelta_concept_localization_material_key(job) ||
                assessment.value("origin_state_ref", "") != job.concept_localization.origin_state_ref ||
                assessment.value("origin_direction_ref", "") != job.concept_localization.origin_direction_ref ||
                assessment.value("material_group_ref", "") != job.teaching_material_group_ref ||
                assessment.value("model_profile_fingerprint", "") != job.seed.model_profile_fingerprint ||
                assessment.value("model_n_embd", size_t{0}) != provider->model_n_embd ||
                assessment.value("model_n_layers", size_t{0}) != provider->model_n_layers ||
                assessment.value("capture_layout_revision", "") != provider->capture_layout_revision ||
                assessment.value("minimum_alignment", -1.0f) != job.concept_localization.minimum_alignment ||
                !assessment.value("experimental_only", false)) {
            error = "FlyDelta layer-family assessment is incompatible";
            return false;
        }
        const auto & bindings = localization.at("layer_directions");
        const auto & serialized = artifact.at("directions");
        if (!bindings.is_array() || bindings.empty() || bindings.size() > 8 ||
                !serialized.is_array() || serialized.size() != bindings.size()) {
            error = "FlyDelta layer-family artifact has incomplete direction bindings";
            return false;
        }
        std::set<int32_t> unique;
        for (size_t index = 0; index < bindings.size(); ++index) {
            const int32_t layer = bindings[index].at("layer_index").get<int32_t>();
            if (layer < 1 || static_cast<size_t>(layer) >= provider->model_n_layers || !unique.insert(layer).second ||
                    std::find(job.concept_localization.layers.begin(), job.concept_localization.layers.end(),
                        static_cast<uint32_t>(layer)) == job.concept_localization.layers.end() ||
                    serialized[index].at("layer_index").get<int32_t>() != layer) {
                error = "FlyDelta layer-family direction is outside its localization domain";
                return false;
            }
            const auto & scans = assessment.at("layers");
            const auto scan = std::find_if(scans.begin(), scans.end(), [&](const auto & entry) {
                return entry.value("layer_index", 0) == layer && entry.value("usable", false);
            });
            if (scan == scans.end()) {
                error = "FlyDelta layer-family direction lacks usable representation diagnostics";
                return false;
            }
            json local;
            if (!daemon_flydelta_read_json(*provider, bindings[index].at("direction_ref").get<std::string>(), local, error)) return false;
            const auto & local_identity = local.at("localization");
            if (local_identity.value("domain", "") != "layer_bound" ||
                    local_identity.value("anchor_layer", 0) != layer ||
                    local_identity.value("capture_set_ref", "") != job.concept_localization.capture_set_ref ||
                    local_identity.value("material_key", "") != common_flydelta_concept_localization_material_key(job) ||
                    local_identity.value("assessment_ref", "") != localization.at("assessment_ref").get<std::string>() ||
                    local.at("directions").size() != 1 || local.at("directions").front() != serialized[index]) {
                error = "FlyDelta layer-family realization does not match its immutable local direction";
                return false;
            }
        }
        if (!daemon_flydelta_parse_directions(*provider, job.seed.candidate_ref, directions, error)) return false;
        daemon_flydelta_concept_target target;
        if (!daemon_flydelta_resolve_concept_target(provider, job, target, error)) return false;
        origin_layer = static_cast<uint32_t>(target.layer_index);
        return true;
    } catch (const std::exception & exception) {
        error = std::string("FlyDelta layer-family artifact is malformed: ") + exception.what();
        return false;
    }
}

bool daemon_flydelta_register_composed_direction(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & source_ref,
        const common_flydelta_low_rank_basis & basis,
        const std::vector<float> & coefficients,
        std::string & reference,
        std::string & error) {
    error.clear();
    if (basis.vectors.empty() || basis.vectors.size() != coefficients.size() ||
            basis.layer_index < 1 || basis.dimension == 0) {
        error = "FlyDelta composed coefficient direction has invalid basis shape";
        return false;
    }
    std::vector<float> values;
    if (!common_flydelta_reconstruct_intervention(
            basis, common_flydelta_coefficient_basis_identity(basis),
            coefficients, values, error)) return false;
    double squared = 0.0;
    std::string identity = source_ref + "\n" + std::to_string(basis.layer_index);
    identity += "\n" + json(coefficients).dump();
    for (const float value : values) squared += static_cast<double>(value) * value;
    if (!std::isfinite(squared) || squared <= 0.0) {
        error = "FlyDelta composed coefficient direction has zero norm";
        return false;
    }
    const float inverse_norm = static_cast<float>(1.0 / std::sqrt(squared));
    for (float & value : values) value *= inverse_norm;
    common_flydelta_basis_direction direction;
    direction.layer_index = basis.layer_index;
    direction.values = std::move(values);
    return daemon_flydelta_register_composed_directions(
        provider, source_ref, {std::move(direction)},
        "flydelta:coefficient-composition", reference, error);
}

bool daemon_flydelta_resolve_evidence_direction_candidates(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const int32_t layer_index,
        const size_t required_count,
        std::vector<common_flydelta_direction_candidate> & candidates,
        std::string & error) {
    error.clear();
    candidates.clear();
    for (const auto & reference : job.behavior_delta_ids) {
        common_flydelta_behavior_delta delta;
        common_flydelta_intervention_credit credit;
        if (!daemon_flydelta_parse_behavior_delta(*provider, reference, delta, credit, error)) {
            return false;
        }
        // Natural Shallow/Deep capacity is based on verified positive
        // evidence. Experimental UNKNOWN/NEUTRAL material belongs to the
        // orthogonal/augmentation paths and must not raise this basis.
        if (credit.outcome != common_flydelta_counterfactual_outcome::helped ||
                !credit.eligible_for_learning || delta.layer_index != layer_index) {
            continue;
        }
        if (delta.behavior_key != job.seed.behavior_key ||
                delta.model_profile_fingerprint != job.seed.model_profile_fingerprint ||
                delta.execution_context_fingerprint != job.seed.execution_context_fingerprint ||
                delta.capture_layout_revision != provider->capture_layout_revision) {
            error = "FlyDelta post-Bootstrap evidence delta is incompatible with the resumed job";
            return false;
        }
        common_flydelta_direction_candidate candidate;
        candidate.kind = common_flydelta_direction_kind::raw_repair;
        candidate.layer_index = delta.layer_index;
        candidate.values = std::move(delta.values);
        candidate.origin = "runtime_verified_evidence";
        candidate.extraction_id = reference;
        candidate.source_samples = 1;
        candidate.retained_samples = 1;
        candidate.experimental_only = false;
        if (!common_flydelta_direction_candidate_validate(
                candidate, provider->model_n_embd, error)) return false;
        candidates.push_back(std::move(candidate));
    }
    if (candidates.size() < required_count) {
        error = "FlyDelta post-Bootstrap phase requires compatible HELPED evidence directions at the selected layer";
        return false;
    }
    return true;
}

bool daemon_flydelta_parse_augmentation_donor(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & reference,
        const common_flydelta_representation_augmentation_state & state,
        const common_flydelta_experiment_job & job,
        daemon_flydelta_augmentation_donor_material & material,
        std::string & error) {
    error.clear();
    json candidate_resource;
    if (!daemon_flydelta_read_json(*provider, reference, candidate_resource, error)) return false;
    const json candidate = candidate_resource.contains("candidate") &&
            candidate_resource["candidate"].is_object()
        ? candidate_resource["candidate"] : candidate_resource;
    const json payload = candidate_resource.contains("payload") &&
            candidate_resource["payload"].is_object()
        ? candidate_resource["payload"] : candidate_resource;
    try {
        material = {};
        auto & value = material.candidate;
        value.schema_version = candidate.value("schema_version", 1);
        value.donor_id = candidate.value("donor_id",
            candidate.value("id", reference));
        value.source_type = candidate.value("source_type", "host_owned");
        value.source_ref = candidate.value("source_ref", reference);
        value.behavior_key = candidate.value("behavior_key", state.behavior_key);
        value.context_payload_ref = candidate.value("context_payload_ref", reference);
        value.qualification_policy = candidate.value(
            "qualification_policy", "host-certified-contextual");
        value.provenance = candidate.value("provenance", reference);
        value.promotable = candidate.value("promotable", false);

        material.target_context_ref = payload.value("target_context_ref",
            payload.value("target_only_ref", job.seed.baseline_ref));
        material.donor_context_ref = payload.value("target_plus_donor_context_ref",
            payload.value("donor_context_ref", ""));
        material.fixture_ref = payload.value("fixture_ref",
            state.target_fixture_ref.empty() ? job.seed.verifier_ref : state.target_fixture_ref);
        material.layer_index = payload.value("layer_index",
            state.selected_region.empty() ? 0 : static_cast<int32_t>(state.selected_region.front()));

        material.qualification.donor_id = value.donor_id;
        const auto qualification = payload.value("qualification", json::object());
        material.qualification.host_evaluated = qualification.value("host_evaluated", false);
        material.qualification.verifier_known = qualification.value("verifier_known", false);
        material.qualification.safe_to_continue = qualification.value("safe_to_continue", false);
        material.qualification.margin_gain = qualification.value("margin_gain", 0.0f);
        material.qualification.decision_margin_available =
            qualification.value("decision_margin_available", false);
        const auto outcome = qualification.value("host_outcome", "unknown");
        if (outcome == "helped") {
            material.qualification.host_outcome =
                common_flydelta_counterfactual_outcome::helped;
        } else if (outcome == "neutral") {
            material.qualification.host_outcome =
                common_flydelta_counterfactual_outcome::neutral;
        } else if (outcome == "harmed") {
            material.qualification.host_outcome =
                common_flydelta_counterfactual_outcome::harmed;
        } else {
            material.qualification.host_outcome =
                common_flydelta_counterfactual_outcome::unknown;
        }
    } catch (const std::exception & exception) {
        error = std::string("FlyDelta augmentation donor resource is malformed: ") +
            exception.what();
        return false;
    }
    if (!common_flydelta_representation_donor_candidate_validate(
            material.candidate, error) || material.candidate.behavior_key != state.behavior_key ||
            material.target_context_ref.empty() || material.donor_context_ref.empty() ||
            material.fixture_ref.empty() || material.layer_index <= 0 ||
            static_cast<size_t>(material.layer_index) >= provider->model_n_layers) {
        if (error.empty()) error = "FlyDelta augmentation donor is incompatible with the resumed state";
        return false;
    }
    if (!common_flydelta_representation_donor_qualification_validate(
            material.qualification, error)) return false;
    return true;
}

bool daemon_flydelta_load_augmentation_material(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & state_ref,
        daemon_flydelta_augmentation_material & material,
        std::string & error) {
    error.clear();
    if (!provider || provider->resources == nullptr || state_ref.empty()) {
        error = "FlyDelta augmentation material store is not configured";
        return false;
    }
    const std::string name = "flydelta-augmentation-material-" +
        hash_sha256_hex(state_ref.data(), state_ref.size()).substr(0, 24) + ".json";
    std::vector<agent_resource_descriptor> descriptors;
    if (!provider->resources->list(provider->authority, descriptors, error)) return false;
    for (auto it = descriptors.rbegin(); it != descriptors.rend(); ++it) {
        if (it->name != name || it->mime_type != "application/json") continue;
        std::string text;
        if (!provider->resources->read_text(
                it->uri, provider->authority, 16U * 1024U * 1024U, text, error)) return false;
        json value;
        try {
            value = json::parse(text);
        } catch (const std::exception & exception) {
            error = std::string("FlyDelta augmentation material JSON is invalid: ") + exception.what();
            return false;
        }
        return daemon_flydelta_augmentation_material_from_json(value, material, error);
    }
    material = {};
    material.state_ref = state_ref;
    return true;
}

bool daemon_flydelta_persist_augmentation_material(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const daemon_flydelta_augmentation_material & material,
        std::string & error) {
    std::string reference;
    return daemon_flydelta_put_json_resource(
        provider,
        "flydelta-augmentation-material-" +
            hash_sha256_hex(material.state_ref.data(), material.state_ref.size()).substr(0, 24) + ".json",
        "flydelta_representation_augmentation_material", material.state_ref,
        daemon_flydelta_augmentation_material_json(material).dump(), reference, error);
}

bool daemon_flydelta_capture_from_reference(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & reference,
        std::shared_ptr<const common_flydelta_hidden_state_capture> & capture,
        std::string & error) {
    json value;
    if (!daemon_flydelta_read_json(*provider, reference, value, error)) return false;
    common_flydelta_hidden_state_capture parsed;
    if (!daemon_flydelta_capture_from_json(value, parsed, error)) return false;
    capture = std::make_shared<const common_flydelta_hidden_state_capture>(std::move(parsed));
    return true;
}

bool daemon_flydelta_augmentation_seed_result(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_representation_augmentation_state & state,
        common_flydelta_search_pipeline_result & result,
        std::string & error) {
    result = {};
    std::vector<common_flydelta_basis_direction> directions;
    if (!daemon_flydelta_parse_directions(*provider, job.seed.candidate_ref, directions, error) ||
            directions.empty()) return false;
    const int32_t layer = state.selected_region.empty()
        ? directions.front().layer_index : static_cast<int32_t>(state.selected_region.front());
    const auto it = std::find_if(directions.begin(), directions.end(), [&](const auto & value) {
        return value.layer_index == layer;
    });
    if (it == directions.end()) {
        error = "FlyDelta augmentation parent surface lacks the selected layer";
        return false;
    }
    common_flydelta_search_pipeline_direction_result direction;
    direction.direction.kind = common_flydelta_direction_kind::raw_repair;
    direction.direction.layer_index = it->layer_index;
    direction.direction.values = it->values;
    direction.direction.origin = "runtime_representation_augmentation";
    direction.direction.extraction_id = job.seed.candidate_ref;
    direction.direction.source_samples = 1;
    direction.direction.retained_samples = 1;
    direction.direction.experimental_only = true;
    result.directions.push_back(std::move(direction));
    result.search_status = common_flydelta_search_status::no_useful_utility;
    return true;
}

bool daemon_flydelta_capture_augmentation_pair(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        daemon_flydelta_augmentation_donor_material & material,
        std::string & error) {
    common_flydelta_arm_batch_request batch;
    batch.batch_id = job.id + ":augmentation-capture:" + material.candidate.donor_id;
    batch.wave_id = "augmentation-donor-capture";
    const std::array<std::string, 2> contexts = {
        material.target_context_ref, material.donor_context_ref};
    for (size_t index = 0; index < contexts.size(); ++index) {
        common_flydelta_arm_request arm;
        arm.job_id = job.id;
        arm.wave_id = batch.wave_id;
        arm.proposal_index = index;
        arm.arm_id = batch.batch_id + (index == 0 ? ":target" : ":target-plus-donor");
        arm.context_ref = contexts[index];
        arm.fixture_ref = material.fixture_ref;
        arm.intervention_ref = job.seed.candidate_ref;
        arm.layer_indices = {static_cast<uint32_t>(material.layer_index)};
        arm.coefficients = {0.0f};
        arm.fresh_context = true;
        arm.request_capture = true;
        arm.request_generation = true;
        arm.max_capture_bytes = 4U * 1024U * 1024U;
        arm.max_generated_tokens = 1;
        if (!common_flydelta_arm_request_validate(arm, error)) return false;
        batch.arms.push_back(std::move(arm));
    }
    common_flydelta_arm_batch_result result;
    if (!daemon_flydelta_execute_batch(provider, batch, result, error) ||
            result.arms.size() != batch.arms.size()) {
        if (error.empty()) error = "FlyDelta augmentation donor capture returned incomplete arms";
        return false;
    }
    if (!result.arms[0].executed || !result.arms[1].executed ||
            result.arms[0].capture_ref.empty() || result.arms[1].capture_ref.empty()) {
        error = "FlyDelta augmentation donor capture did not produce both captures";
        return false;
    }
    material.target_capture_ref = result.arms[0].capture_ref;
    material.donor_capture_ref = result.arms[1].capture_ref;
    return true;
}

bool daemon_flydelta_capture_from_reference(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & reference,
        std::shared_ptr<const common_flydelta_hidden_state_capture> & capture,
        std::string & error);



} // namespace agent_daemon_flydelta_internal
