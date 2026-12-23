#include "agent-learning-producer.h"
#include "agent-learning-ingress.h"
#include "agent/adaptation/learning-domain-policy.h"
#include "resource/resource-contract.h"
#include "agent/contracts/agent-result.h"
#include "hash/hash.h"
#include "log.h"
#include <atomic>
#include <mutex>
#include <set>

common_agent_generation_result agent_generate_observed(common_agent_inference & inference,
        const common_agent_generation_request & request, const std::vector<common_chat_tool> & tools,
        common_agent_tool_output_format format, const std::shared_ptr<agent_learning_producer> & producer) {
    auto result = inference.generate_result(request);
    if (producer) {
        try { producer->generation(request, result, tools, format); } catch (...) {}
    }
    return result;
}

void agent_observe_tool_binding(const std::shared_ptr<agent_learning_producer> & producer,
        const common_agent_tool_call & model_call, const common_agent_tool_call & execution_call) noexcept {
    if (producer) {
        try { producer->bound_call(model_call, execution_call); } catch (...) {}
    }
}

void agent_observe_tool_execution(const std::shared_ptr<agent_learning_producer> & producer,
        const common_agent_tool_call & call, const common_tool_execution_result & result) noexcept {
    if (producer) {
        try { producer->execution(call, result); } catch (...) {}
    }
}


namespace {
using json = nlohmann::ordered_json;

class observed_inference final : public common_agent_inference {
public:
    observed_inference(common_agent_inference & inner, std::shared_ptr<agent_learning_producer> producer)
        : inner(inner), producer(std::move(producer)) {}
    size_t context_capacity_tokens() const override { return inner.context_capacity_tokens(); }
    std::optional<size_t> count_context_text_tokens(const std::string & text) const override {
        return inner.count_context_text_tokens(text);
    }
    bool generate(const common_agent_generation_request & request, common_agent_generation_result & result) override {
        try {
            const bool ok = inner.generate(request, result);
            observe(request, result);
            return ok;
        } catch (const std::exception & exception) {
            auto failed = result;
            failed.status = common_agent_generation_status::errored;
            failed.error_message = exception.what();
            observe(request, failed);
            throw;
        }
    }
    bool generate_batch(const std::vector<common_agent_generation_request> & requests,
            std::vector<common_agent_generation_result> & results) override {
        try {
            const bool ok = inner.generate_batch(requests, results);
            for (size_t i = 0; i < requests.size(); ++i) {
                if (i < results.size()) observe(requests[i], results[i]);
                else {
                    common_agent_generation_result missing;
                    missing.status = common_agent_generation_status::errored;
                    missing.error_message = "backend omitted a batch result";
                    observe(requests[i], missing);
                }
            }
            return ok;
        } catch (const std::exception & exception) {
            for (size_t i = 0; i < requests.size(); ++i) {
                auto failed = i < results.size() ? results[i] : common_agent_generation_result{};
                failed.status = common_agent_generation_status::errored;
                failed.error_message = exception.what();
                observe(requests[i], failed);
            }
            throw;
        }
    }
    bool score_teacher_forced_choice(const common_agent_teacher_forced_choice_request & request,
            common_agent_teacher_forced_choice_result & result) override {
        return inner.score_teacher_forced_choice(request, result);
    }
    bool score_teacher_forced_choice_batch(const common_agent_teacher_forced_choice_batch_request & request,
            common_agent_teacher_forced_choice_batch_result & result) override {
        return inner.score_teacher_forced_choice_batch(request, result);
    }
private:
    void observe(const common_agent_generation_request & request, const common_agent_generation_result & result) noexcept {
        if (!producer) return;
        try { producer->decision(request, result, {++sequence, "model", common_agent_generation_purpose_name(request.purpose)}); }
        catch (const std::exception & exception) { LOG_WRN("learning ingress: decision observer failed: %s\n", exception.what()); }
        catch (...) { LOG_WRN("learning ingress: decision observer failed: unknown exception\n"); }
    }
    common_agent_inference & inner;
    std::shared_ptr<agent_learning_producer> producer;
    std::atomic<uint64_t> sequence{0};
};

// Resource-backed observation is independent of task verification. The existing
// specialized producer remains responsible for creating certified teaching data.
class learning_ingress final : public agent_learning_producer {
public:
    learning_ingress(agent_resource_store * resources, common_agent_request request,
            std::shared_ptr<agent_learning_producer> teaching, std::string source_class,
            common_learning_domain_policy policy)
        : resources(resources), request(std::move(request)), teaching(std::move(teaching)),
          source_class(std::move(source_class)), policy(std::move(policy)) {
        if (!resources) return;
        agent_resource_read_authority authority;
        authority.namespace_id = this->request.namespace_id; authority.session_id = this->request.session_id;
        authority.project_id = this->request.project_id; authority.turn_id = this->request.turn_id;
        std::vector<agent_resource_descriptor> rows; std::string error;
        if (!resources->list(authority, rows, error) || rows.size() > 4096) {
            persistence_ready = false; ++status.errors;
            LOG_WRN("learning ingress: idempotency lookup unavailable\n"); return;
        }
        for (const auto & row : rows) {
            if (row.turn_id != this->request.turn_id || row.source_provider != "learning" ||
                    (row.metadata.purpose != "learning_decision" && row.metadata.purpose != "learning_attempt" && row.metadata.purpose != "learning_admission")) continue;
            if (row.metadata.content_hash != "sha256:" + row.sha256) {
                persistence_ready = false; ++status.errors; continue;
            }
            seen.insert(row.sha256); status.bytes += row.size_bytes;
            if (row.metadata.purpose == "learning_decision" && status.bytes <= 16U*1024U*1024U) {
                std::string text, read_error;
                if (resources->read_text(row.uri, authority, 1024U*1024U, text, read_error)) {
                    const auto value = json::parse(text, nullptr, false);
                    if (value.is_object()) candidates.push_back({{"source_ref",row.uri},{"observation",value}});
                }
            }
        }
    }
    void decision(const common_agent_generation_request & input, const common_agent_generation_result & output,
            const agent_learning_decision_observation & observation) override {
        if (!allows(input.purpose)) return;
        json context{{"messages", json::parse(common_chat_msgs_to_json_oaicompat(input.messages).dump())},
            {"tool_choice", int(input.tool_choice)}, {"json_schema", input.json_schema}, {"grammar", input.grammar},
            {"n_predict", input.options.n_predict}};
        context["tools"] = json::array();
        for (const auto & tool : input.tools) context["tools"].push_back({{"name", tool.name},
            {"description", tool.description}, {"parameters", tool.parameters}});
        // These are generation inputs, not an instruction to rewrite/replay
        // arbitrary prompts. Qualification requires a registered typed adapter.
        json value = envelope("learning-decision.v1");
        value["sequence"] = observation.sequence;
        value["actor"] = observation.actor; value["stage"] = observation.stage;
        value["trace_id"] = input.trace_id.value_or("");
        value["context"] = std::move(context);
        value["output"] = {{"content", output.content}, {"status", common_agent_generation_status_name(output.status)},
            {"stop", common_agent_generation_stop_reason_name(output.stop_reason)}, {"error", output.error_message}};
        value["execution_identity"] = common_learning_execution_json(output.execution_identity ?
            *output.execution_identity : common_learning_execution_identity{});
        value["reference_execution"] = false;
        value["replayable_text_input"] = input.input_resources.empty() && !input.resource_chunk;
        value["status"] = "pending";
        value["reasons"] = json::array({"typed_verification_required"});
        if (!output.execution_identity || !common_learning_execution_known(*output.execution_identity))
            value["reasons"].push_back("execution_identity_unknown");
        if (!input.input_resources.empty() || input.resource_chunk) value["reasons"].push_back("external_input_capture_required");
        const auto reference = persist(value, "learning_decision");
        if (!reference.empty()) {
            std::lock_guard<std::mutex> lock(mutex);
            auto document = value; document["kind"] = "learning_decision";
            candidates.push_back({{"source_ref",reference},{"observation",document}});
        }
    }
    json review_candidates() const override {
        std::lock_guard<std::mutex> lock(mutex); return candidates;
    }
    bool record_admission(const json & value) override {
        auto document = envelope("learning-admission.v1");
        document.update(value);
        return !persist(document, "learning_admission").empty();
    }
    void generation(const common_agent_generation_request & input, const common_agent_generation_result & output,
            const std::vector<common_chat_tool> & tools, common_agent_tool_output_format format) override {
        if (teaching) teaching->generation(input, output, tools, format);
    }
    void bound_call(const common_agent_tool_call & model_call, const common_agent_tool_call & execution_call) override {
        if (teaching) teaching->bound_call(model_call, execution_call);
    }
    void execution(const common_agent_tool_call & call, const common_tool_execution_result & result) override {
        if (teaching) teaching->execution(call, result);
    }
    void answer_generation(const common_agent_generation_request & input, const common_agent_generation_result & output,
            const json & handles) override {
        if (teaching) teaching->answer_generation(input, output, handles);
    }
    void completed(const common_plan_state & plan, const common_agent_result * result) override {
        if (policy.configured && !policy.planning && !policy.tool_use && !policy.research && !policy.procedure_learning) return;
        if (teaching) {
            try { teaching->completed(plan, result); }
            catch (...) { LOG_WRN("learning ingress: teaching completion failed\n"); }
        }
        checkpoint(plan, result);
    }
    void checkpoint(const common_plan_state & plan, const common_agent_result * result) {
        if (policy.configured && !policy.planning && !policy.tool_use && !policy.research && !policy.procedure_learning) return;
        json value = envelope("learning-attempt.v1");
        value["actor"] = "host"; value["stage"] = "workflow_checkpoint";
        value["plan_ref"] = plan.id; value["source_revision"] = plan.source_revision;
        value["prediction_status"] = "not_recorded_before_evaluation";
        value["status"] = "pending"; value["reasons"] = json::array({"typed_verification_required"});
        if (plan.workflow_definition) {
            value["workflow_ref"] = plan.workflow_definition->workflow_ref;
            value["workflow_revision"] = plan.workflow_definition->workflow_revision;
        }
        if (result) value["outcome"] = {{"error", result->error}, {"reflected", result->reflected}, {"revised", result->revised}};
        value["steps"] = json::array();
        for (const auto & step : plan.steps) value["steps"].push_back({{"id", step.id}, {"objective", step.objective},
            {"intended_contribution", step.intended_contribution}, {"status", int(step.status)},
            {"result_summary", step.result_summary.value_or("")}});
        value["evidence"] = json::array();
        for (const auto & evidence : plan.observations) value["evidence"].push_back({{"id", evidence.id},
            {"source", evidence.source}, {"evidence_ids", evidence.evidence_ids}});
        if (result && result->research_workspace_checkpoint) {
            const auto & workspace = result->research_workspace_checkpoint->workspace;
            value["research"] = {{"workspace_id", workspace.workspace_id}, {"revision", workspace.revision},
                {"research_id", workspace.research_id}, {"iterations_completed", workspace.iterations_completed}};
            value["research"]["tasks"] = json::array();
            for (const auto & task : workspace.tasks) value["research"]["tasks"].push_back({{"id", task.task_id},
                {"gap_id", task.gap_id}, {"status", int(task.status)}, {"attempt", task.attempt},
                {"dependency_ids", task.dependency_ids}});
            value["research"]["gaps"] = json::array();
            for (const auto & gap : workspace.gaps) value["research"]["gaps"].push_back({{"id", gap.gap_id},
                {"question", gap.question}, {"status", int(gap.status)}, {"assessment", int(gap.assessment)},
                {"evidence_ids", gap.evidence_ids}});
        }
        persist(value, "learning_attempt");
        const auto status = ingress_status();
        LOG_INFV(LOG_LEVEL_WARN, "learning ingress: observed=%zu pending=%zu duplicates=%zu dropped=%zu errors=%zu bytes=%zu\n",
            status.observed, status.pending, status.duplicate, status.dropped, status.errors, status.bytes);
    }
    agent_learning_ingress_status ingress_status() const override {
        std::lock_guard<std::mutex> lock(mutex);
        return status;
    }
private:
    bool allows(common_agent_generation_purpose purpose) const {
        if (!policy.configured) return true;
        switch (purpose) {
            case common_agent_generation_purpose::planner:
            case common_agent_generation_purpose::plan_selection:
            case common_agent_generation_purpose::blueprint_selection:
            case common_agent_generation_purpose::blueprint_binding:
                return policy.planning || policy.procedure_learning;
            case common_agent_generation_purpose::reflection:
            case common_agent_generation_purpose::reasoning:
                return policy.planning || policy.research || policy.procedure_learning;
            case common_agent_generation_purpose::operation_selection:
            case common_agent_generation_purpose::tool_family_selection:
            case common_agent_generation_purpose::tool_followup:
                return policy.tool_use;
            case common_agent_generation_purpose::resource_chunk_extraction:
                return policy.research || policy.tool_use;
            case common_agent_generation_purpose::memory_learning:
                return policy.procedure_learning;
            default:
                return policy.planning || policy.tool_use || policy.research || policy.procedure_learning;
        }
    }
    json envelope(const char * schema) const {
        return {{"schema", schema}, {"schema_version", 1}, {"source_class", source_class},
            {"task_fingerprint", hash_sha256_hex(request.prompt.data(),request.prompt.size())},
            {"namespace_id", request.namespace_id}, {"project_id", request.project_id},
            {"session_id", request.session_id}, {"turn_id", request.turn_id}};
    }
    std::string persist(const json & value, const char * purpose) {
        auto document = value;
        document["kind"] = purpose;
        const auto text = document.dump();
        const auto id = hash_sha256_hex(text.data(), text.size());
        std::lock_guard<std::mutex> lock(mutex);
        if (seen.count(id)) { ++status.duplicate; return {}; }
        if (!resources || !persistence_ready || text.size() > 1024U*1024U || status.bytes + text.size() > 16U*1024U*1024U || seen.size() >= 128) {
            ++status.dropped; LOG_WRN("learning ingress: observation/resource budget unavailable\n"); return {};
        }
        agent_resource_put_request put;
        put.name = std::string("learning-") + id + ".json";
        put.mime_type = "application/json"; put.text = text;
        put.namespace_id = request.namespace_id; put.project_id = request.project_id;
        put.session_id = request.session_id; put.turn_id = request.turn_id;
        put.scope = common_runtime_resource_scope::session;
        put.source_provider = "learning"; put.source_tool = purpose;
        put.metadata.purpose = purpose; put.metadata.content_hash = "sha256:" + id;
        agent_resource_descriptor saved; std::string error;
        if (!resources->put_text(put, saved, error)) {
            ++status.errors; LOG_WRN("learning ingress: resource persistence failed: %s\n", error.c_str()); return {};
        }
        seen.insert(id); ++status.observed;
        if (document.value("status",std::string("pending")) == "pending") ++status.pending;
        status.bytes += text.size();
        return saved.uri;
    }
    agent_resource_store * resources;
    common_agent_request request;
    std::shared_ptr<agent_learning_producer> teaching;
    std::string source_class;
    common_learning_domain_policy policy;
    bool persistence_ready = true;
    mutable std::mutex mutex;
    std::set<std::string> seen;
    json candidates = json::array();
    agent_learning_ingress_status status;
};
}

std::unique_ptr<common_agent_inference> make_agent_observed_inference(
        common_agent_inference & inference, std::shared_ptr<agent_learning_producer> producer) {
    return std::make_unique<observed_inference>(inference, std::move(producer));
}

std::shared_ptr<agent_learning_producer> make_agent_learning_ingress(
        agent_resource_store * resources, const common_agent_request & request,
        std::shared_ptr<agent_learning_producer> teaching, std::string source_class) {
    return std::make_shared<learning_ingress>(resources, request, std::move(teaching), std::move(source_class), common_learning_domain_policy{});
}

std::shared_ptr<agent_learning_producer> make_agent_learning_ingress(
        agent_resource_store * resources, const common_agent_request & request,
        std::shared_ptr<agent_learning_producer> teaching, const common_learning_domain_policy & policy,
        std::string source_class) {
    return std::make_shared<learning_ingress>(resources, request, std::move(teaching), std::move(source_class), policy);
}

void agent_observe_learning_checkpoint(const std::shared_ptr<agent_learning_producer> & producer,
        const common_plan_state & plan, const common_agent_result * result) noexcept {
    try {
        if (auto ingress = std::dynamic_pointer_cast<learning_ingress>(producer)) ingress->checkpoint(plan, result);
    } catch (...) { LOG_WRN("learning ingress: boundary checkpoint failed\n"); }
}
