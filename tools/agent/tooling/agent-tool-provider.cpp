#include "agent/interaction-native.h"
#include "agent/tooling/contracts/project-source-contract.h"
#include "agent-tool-provider.h"
#include "plan/plan-bindings.h"
#include "agent-tool-result-json-contract.h"
#include "agent/agent-runtime.h"

#include "agent/tooling/registry/tool-registry.h"
#include "agent/tooling/adapters/families/investigation-adapters.h"
#include "agent/tooling/adapters/families/graph-adapters.h"
#include "json-schema-validator.h"
#include "agent/tooling/schema/tool-schema-compact.h"
#include "agent/tooling/routing/tool-navigation.h"
#include "agent/visualization/visualization-contract.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <nlohmann/json.hpp>

using json = nlohmann::ordered_json;

namespace {

void fill_repair_skeleton(
        common_agent_tool_repair_context & result,
        const std::string & schema_json) {
    const auto schema = json::parse(schema_json, nullptr, false);
    if (!schema.is_object() || !schema.contains("properties") || !schema["properties"].is_object()) return;
    json skeleton = json::object();
    std::vector<std::string> required;
    if (schema.contains("required") && schema["required"].is_array()) {
        for (const auto & item : schema["required"]) {
            if (item.is_string()) required.push_back(item.get<std::string>());
        }
    }
    size_t count = 0;
    for (const auto & name : required) {
        if (count++ >= 24 || !schema["properties"].contains(name)) break;
        const auto & property = schema["properties"][name];
        if (property.contains("default")) skeleton[name] = property["default"];
        else if (property.contains("minimum") &&
                (property.value("type", "") == "integer" || property.value("type", "") == "number")) {
            skeleton[name] = property["minimum"];
        }
        else if (property.value("type", "") == "string") skeleton[name] = "";
        else if (property.value("type", "") == "integer" || property.value("type", "") == "number") skeleton[name] = 0;
        else if (property.value("type", "") == "boolean") skeleton[name] = false;
        else if (property.value("type", "") == "array") skeleton[name] = json::array();
        else skeleton[name] = json::object();
    }
    result.arguments_skeleton = skeleton.dump();
}

size_t effective_result_limit(
        const agent_tool_context & context,
        const common_tool_definition & definition) {
    return std::min(context.default_max_result_bytes, definition.max_result_bytes);
}

bool tool_async_enabled(
        const agent_tool_context & context,
        const std::string & tool_name) {
    return std::find(
        context.async_exposed_tool_names.begin(),
        context.async_exposed_tool_names.end(),
        tool_name) != context.async_exposed_tool_names.end();
}

std::chrono::steady_clock::time_point effective_async_deadline(
        const agent_tool_context & context,
        uint32_t timeout_ms) {
    auto deadline = context.execution_control.deadline.value_or(
        std::chrono::steady_clock::time_point::max());
    if (timeout_ms > 0) {
        deadline = std::min(
            deadline,
            std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms));
    }
    return deadline;
}

bool is_definition_allowed(
        const common_tool_definition & definition,
        const common_tool_registry & registry,
        const agent_tool_context & context) {
    if (!context.allowed_exposed_tool_names.empty() &&
            std::find(context.allowed_exposed_tool_names.begin(), context.allowed_exposed_tool_names.end(), definition.name) == context.allowed_exposed_tool_names.end()) {
        return false;
    }
    if (!registry.matches_binding(definition.name, definition.version, definition.executor_id)) {
        return false;
    }

    switch (definition.risk_class) {
        case common_tool_risk_class::session_state:
            return !context.scope.session_id.empty() && !registry.is_read_only(definition.name) &&
                !registry.is_policy_gated(definition.name);
        case common_tool_risk_class::local_read:
            return registry.is_read_only(definition.name);

        case common_tool_risk_class::network_read:
            return context.allow_network && registry.is_read_only(definition.name);

        case common_tool_risk_class::memory_proposal:
            return context.allow_memory_proposals &&
                context.allow_policy_gated_writes &&
                definition.requires_confirmation &&
                registry.is_policy_gated(definition.name);

        case common_tool_risk_class::plan_proposal:
            return context.allow_plan_proposals &&
                context.allow_policy_gated_writes &&
                definition.requires_confirmation &&
                registry.is_policy_gated(definition.name);

        case common_tool_risk_class::artifact_write:
            return context.allow_policy_gated_writes &&
                definition.requires_confirmation &&
                registry.is_policy_gated(definition.name);

        case common_tool_risk_class::sandbox_execution:
            return context.allow_policy_gated_writes &&
                definition.requires_confirmation &&
                registry.is_policy_gated(definition.name);
    }

    return false;
}

agent_tool_result make_failure_result(
        const agent_tool_call & call,
        std::string failure_code,
        common_tool_failure_class failure_class,
        bool retryable,
        std::string safe_summary,
        std::string raw_diagnostic = {}) {
    return make_agent_tool_failure_result(
        call,
        std::move(failure_code),
        failure_class,
        retryable,
        std::move(safe_summary),
        std::move(raw_diagnostic));
}

agent_tool_result make_execution_control_failure_result(
        const agent_tool_context & context,
        const agent_tool_call & call) {
    if (context.execution_control.is_cancel_requested()) {
        return make_failure_result(
            call,
            "tool_call_cancelled",
            common_tool_failure_class::execution,
            false,
            "The tool call was cancelled by the host runtime.",
            context.execution_control.stop_reason());
    }
    if (context.execution_control.is_deadline_exceeded()) {
        return make_failure_result(
            call,
            "tool_call_deadline_exceeded",
            common_tool_failure_class::timeout,
            false,
            "The tool call exceeded the host turn deadline.",
            context.execution_control.stop_reason());
    }
    return {};
}

uint32_t effective_timeout_ms(
        const agent_tool_context & context,
        const common_tool_definition & definition) {
    return definition.timeout_ms > 0 ? definition.timeout_ms : context.default_timeout_ms;
}

agent_tool_result normalize_execution_result(
        const agent_tool_context & context,
        const common_tool_definition & definition,
        const agent_tool_call & call,
        const common_tool_execution_result & execution) {
    if (!execution.ok) {
        auto result = make_failure_result(
            call,
            execution.failure_code.empty() ? "tool_call_rejected" : execution.failure_code,
            execution.failure_class,
            execution.retryable,
            execution.safe_summary.empty() ? "The tool call was rejected by its native contract or executor." : execution.safe_summary,
            execution.raw_diagnostic);
        result.resource_refs = execution.resource_refs;
        result.dataset_refs = execution.dataset_refs;
        auto payload = make_agent_tool_failure_payload_json(result.failure_code, result.safe_summary,
            result.retryable, result.failure_class, result.resource_refs, result.dataset_refs);
        if (!execution.output.empty()) {
            const auto evidence = json::parse(execution.output, nullptr, false);
            if (!evidence.is_discarded() && execution.output.size() <= effective_result_limit(context, definition))
                payload["result"] = evidence;
            else payload["result_omitted"] = true;
        }
        result.content_json = payload.dump();
        result.http = execution.http;
        return result;
    }

    const size_t result_limit = effective_result_limit(context, definition);
    if (execution.output.size() > result_limit) {
        return make_failure_result(
            call,
            "tool_result_too_large",
            common_tool_failure_class::limit,
            false,
            "The tool result exceeded the configured result limit.",
            "tool result bytes exceeded configured limit");
    }

    for (const auto & dataset : execution.dataset_refs) {
        std::string dataset_error;
        if (!validate_common_agent_dataset_ref(dataset, dataset_error)) {
            return make_failure_result(
                call,
                "tool_dataset_ref_invalid",
                common_tool_failure_class::validation,
                false,
                "The native tool returned an invalid dataset reference.",
                dataset_error);
        }
    }

    auto result = make_agent_tool_json_success_result(
        call,
        execution.output,
        execution.content_summary.empty() ? definition.description : execution.content_summary,
        execution.resource_refs, execution.dataset_refs);
    result.http = execution.http;
    return result;
}

bool is_mcp_definition_allowed(
        const mcp_agent_tool_definition & definition,
        const std::string & exposed_name,
        const agent_tool_context & context) {
    if (!context.allowed_exposed_tool_names.empty() &&
            std::find(context.allowed_exposed_tool_names.begin(), context.allowed_exposed_tool_names.end(), exposed_name) == context.allowed_exposed_tool_names.end()) {
        return false;
    }
    if (definition.uses_network && !context.allow_network) {
        return false;
    }
    if (definition.writes_memory &&
            (!context.allow_memory_proposals || !context.allow_policy_gated_writes || !definition.requires_confirmation)) {
        return false;
    }
    if (definition.writes_plan &&
            (!context.allow_plan_proposals || !context.allow_policy_gated_writes || !definition.requires_confirmation)) {
        return false;
    }
    if (!definition.read_only &&
            !definition.writes_memory &&
            !definition.writes_plan &&
            !context.allow_policy_gated_writes) {
        return false;
    }
    return true;
}

std::string make_mcp_exposed_name(
        const std::string & prefix,
        const std::string & tool_name) {
    // Preserve namespaced canonical MCP names; a provider id must not turn
    // math.calculate into a transport-specific local_math family.
    if (tool_name.find('.') != std::string::npos) {
        return tool_name;
    }
    if (prefix.empty()) {
        return tool_name;
    }
    if (prefix.back() == '.' || prefix.back() == '_') {
        return prefix + tool_name;
    }
    return prefix + "_" + tool_name;
}

agent_tool_result normalize_mcp_execution_result(
        const agent_tool_call & call,
        const mcp_agent_tool_call_result & execution,
        size_t result_limit) {
    if (!execution.ok) {
        auto result = make_failure_result(
            call,
            execution.failure_code.empty() ? "mcp.tool_call_failed" : execution.failure_code,
            execution.failure_class,
            execution.retryable,
            execution.safe_summary.empty() ? "The MCP tool call failed." : execution.safe_summary,
            execution.raw_diagnostic);
        result.http = execution.http;
        return result;
    }

    // Some providers mirror their JSON body into textContent. Retain it once,
    // rather than charging twice or rendering the full body as its own summary.
    std::string summary = execution.safe_summary.empty() ? execution.text_content : execution.safe_summary;
    if (!execution.structured_content_json.empty() && summary == execution.structured_content_json) {
        summary.clear();
    }
    const auto & retained_text = execution.structured_content_json.empty() ? execution.text_content : summary;
    if (execution.structured_content_json.size() > result_limit ||
            retained_text.size() > result_limit - execution.structured_content_json.size()) {
        return make_failure_result(
            call,
            "tool_result_too_large",
            common_tool_failure_class::limit,
            false,
            "The MCP tool result exceeded the configured result limit.",
            "MCP tool result bytes exceeded configured limit");
        }

    for (const auto & dataset : execution.dataset_refs) {
        std::string dataset_error;
        if (!validate_common_agent_dataset_ref(dataset, dataset_error)) {
            return make_failure_result(
                call,
                "tool_dataset_ref_invalid",
                common_tool_failure_class::validation,
                false,
                "The MCP tool returned an invalid dataset reference.",
                dataset_error);
        }
    }

    if (!execution.structured_content_json.empty()) {
        auto result = make_agent_tool_structured_success_result(
            call,
            execution.structured_content_json,
            summary,
            execution.resource_refs, execution.dataset_refs);
        result.http = execution.http;
        return result;
    }

    auto result = make_agent_tool_text_success_result(
        call,
        execution.text_content,
        execution.text_content,
        execution.resource_refs, execution.dataset_refs);
    result.http = execution.http;
    return result;
}

class native_agent_tool_view : public agent_tool_view {
public:
    native_agent_tool_view(
            agent_tool_context context,
            common_tool_registry registry,
            std::vector<common_chat_tool> chat_tools,
            std::map<std::string, common_tool_definition> definitions,
            common_tool_registry user_review_registry,
            common_native_tool_bindings source_bindings,
            std::shared_ptr<const common_tool_catalog> source_catalog)
        : context(std::move(context))
        , source_bindings(std::move(source_bindings))
        , source_catalog(std::move(source_catalog))
        , registry(std::move(registry))
        , user_review_registry(std::move(user_review_registry))
        , chat_tool_list(std::move(chat_tools))
        , definitions(std::move(definitions)) {
        for (const auto & tool : chat_tool_list) {
            const auto metadata = json::parse(tool.mcp_ui_metadata,nullptr,false);
            const auto visibility = metadata.is_object() ? metadata.value("visibility",json::array()) : json::array();
            const bool app_only = visibility.is_array() && std::find(visibility.begin(),visibility.end(),"app") != visibility.end() &&
                std::find(visibility.begin(),visibility.end(),"model") == visibility.end();
            if (app_only) app_only_tool_list.push_back(tool); else model_tool_list.push_back(tool);
        }
    }

    const std::vector<common_chat_tool> & chat_tools() const override {
        return model_tool_list;
    }
    const std::vector<common_chat_tool> & app_tools() const override {
        return app_only_tool_list;
    }

    bool describe_tool_dataflow(
            const std::string & name,
            common_plan_tool_dataflow_contract & contract,
            std::string & error) const override {
        if (!exposes_tool(name)) { error.clear(); return false; }
        const auto it = definitions.find(name);
        if (it == definitions.end()) { error.clear(); return false; }
        return common_plan_dataflow_contract_from_schemas(
            it->second.name,
            it->second.input_schema_json,
            it->second.result_schema_json,
            contract,
            error);
    }

    common_agent_tool_repair_context make_repair_context(
            const std::string & name,
            const std::string &,
            const std::string & validation_error) const override {
        common_agent_tool_repair_context result;
        result.tool_name = name;
        result.validation_error = validation_error;
        for (const auto & tool : chat_tool_list) {
            if (tool.name == name) {
                result.available_tools.push_back(tool.name);
                result.compact_contract = tool.description;
            }
        }
        const auto it = definitions.find(name);
        if (it != definitions.end()) fill_repair_skeleton(result, it->second.input_schema_json);
        std::sort(result.available_tools.begin(), result.available_tools.end());
        return result;
    }

    bool exposes_tool(const std::string & name) const override {
        return std::any_of(chat_tool_list.begin(), chat_tool_list.end(), [&](const common_chat_tool & tool) {
            return tool.name == name;
        });
    }

    bool is_read_only(const std::string & name) const override {
        return exposes_tool(name) && registry.is_read_only(name);
    }

    bool is_mcp_app_read_only(const std::string & name) const override {
        if (!registry.is_read_only(name) || registry.is_policy_gated(name)) return false;
        const auto it = std::find_if(chat_tool_list.begin(), chat_tool_list.end(), [&](const common_chat_tool & tool) {
            return tool.name == name;
        });
        if (it == chat_tool_list.end()) return false;
        const auto ui = json::parse(it->mcp_ui_metadata, nullptr, false);
        if (!ui.is_object()) return false;
        const auto visibility = ui.value("visibility", json::array());
        return visibility.is_array() &&
            std::find(visibility.begin(), visibility.end(), "app") != visibility.end();
    }

    bool is_mcp_app_write_authorized(const std::string & name) const override {
        const auto it=std::find_if(chat_tool_list.begin(),chat_tool_list.end(),[&](const common_chat_tool & tool){return tool.name==name;});
        if(it==chat_tool_list.end()||!it->mcp_app_write_authorized)return false;
        const auto metadata=json::parse(it->mcp_ui_metadata,nullptr,false);
        if(!metadata.is_object())return false;
        const auto resource_uri = metadata.value("resourceUri",std::string{});
        const bool document_write = name=="document.create"||name=="document.import"||name=="document.save"||
            name=="document.propose_patch"||name=="document.apply_patch";
        const bool investigation_write = name=="investigate.case.create"||name=="investigate.collect"||name=="investigate.log.import"||
            name=="investigate.source.attach"||name=="investigate.document.prepare"||
            name=="investigate.statement.record"||name=="investigate.association.review"||
            name=="investigate.claim.hypothesize"||name=="investigate.report.compose"||
            name=="visualize.snapshot";
        if ((document_write && resource_uri!="ui://llama-agent/apps/document-editor") ||
                (investigation_write && resource_uri!="ui://llama-agent/apps/investigation-workspace") ||
                (!document_write && !investigation_write)) return false;
        const auto visibility=metadata.value("visibility",json::array());
        return visibility.is_array()&&std::find(visibility.begin(),visibility.end(),"app")!=visibility.end();
    }

    bool is_web_read_only(const std::string & name) const override {
        return (registry.is_read_only(name) && !registry.is_policy_gated(name)) || is_mcp_app_read_only(name);
    }

    bool app_tool_provenance(
            const std::string & name,
            std::string & provider_id,
            std::string & server_tool_name) const override {
        const auto it = std::find_if(chat_tool_list.begin(), chat_tool_list.end(), [&](const common_chat_tool & tool) {
            return tool.name == name;
        });
        if (it == chat_tool_list.end()) return false;
        const auto ui = json::parse(it->mcp_ui_metadata, nullptr, false);
        if (!ui.is_object()) return false;
        const auto visibility = ui.value("visibility", json::array());
        if (!visibility.is_array() || std::find(visibility.begin(), visibility.end(), "app") == visibility.end()) return false;
        provider_id = it->mcp_provider_id;
        server_tool_name = it->mcp_server_tool_name.empty() ? it->name : it->mcp_server_tool_name;
        return true;
    }

    bool is_policy_gated(const std::string & name) const override {
        return exposes_tool(name) && registry.is_policy_gated(name);
    }

    common_learning_tool_metadata learning_metadata(const std::string & name) const override {
        if (!exposes_tool(name)) return {};
        return {common_agent_tool_family_name(name), "native"};
    }

    bool validate(const agent_tool_call & call, std::string & error) const override {
        if (!exposes_tool(call.name)) {
            error = "tool is unavailable in this runtime view";
            return false;
        }
        return registry.validate({call.name, call.arguments_json}, error);
    }

    agent_tool_result call(
            const agent_tool_call & call,
            std::string & error) override {
        return execute_sync(call, error);
    }

    bool call_mcp_app_tool(
            const std::string & app_tool_name,
            const agent_tool_call & call,
            agent_tool_result & result,
            std::string & error) override {
        const auto find_ui_resource = [&](const std::string & name) {
            const auto it = std::find_if(chat_tool_list.begin(), chat_tool_list.end(), [&](const common_chat_tool & tool) {
                return tool.name == name;
            });
            if (it == chat_tool_list.end()) return std::string();
            const auto metadata = json::parse(it->mcp_ui_metadata, nullptr, false);
            if (!metadata.is_object() || !metadata.contains("resourceUri")) return std::string();
            const auto visibility = metadata.value("visibility", json::array());
            if (!visibility.is_array() || std::find(visibility.begin(), visibility.end(), "app") == visibility.end()) return std::string();
            return metadata.value("resourceUri", std::string());
        };
        const auto app_uri = find_ui_resource(app_tool_name);
        const auto target_uri = find_ui_resource(call.name);
        const bool app_write=is_mcp_app_write_authorized(call.name);
        if (app_uri.empty() || app_uri != target_uri ||
                (!registry.is_read_only(call.name)&&!app_write) ||
                (!app_write&&registry.is_policy_gated(call.name))) {
            error = "MCP App may call only an authorized app-visible native tool attached to its UI";
            return false;
        }
        result = execute_sync(call, error, call.name == "investigate.association.review");
        return result.ok;
    }

    bool supports_async_call(const std::string & name) const override {
        if (context.profile_snapshot) {
            const auto review = context.profile_snapshot->operation_reviews.find(name);
            if (review != context.profile_snapshot->operation_reviews.end() && review->second == "ask") return false;
        }
        return name != "interaction.request" && exposes_tool(name) && tool_async_enabled(context, name);
    }

    bool begin_call_async(
            const agent_tool_call & call,
            agent_tool_pending_call & pending,
            std::string & error) override {
        if (!supports_async_call(call.name)) {
            error = "tool is not configured for asynchronous execution in this runtime view";
            return false;
        }
        if (!reserve_call_slot(call, error)) {
            return false;
        }

        pending = {};
        pending.kind = common_runtime_operation_kind::tool;
        pending.subject_name = call.name;
        pending.operation_id = "native-tool-op-" + std::to_string(++next_async_operation_id);
        const auto cancellation = std::make_shared<common_agent_runtime_cancellation_state>();
        agent_tool_context async_context = context;
        async_context.execution_control.cancellation = cancellation;
        async_context.execution_control.deadline = effective_async_deadline(
            context,
            effective_timeout_ms(context, definitions.at(call.name)));
        pending.deadline = *async_context.execution_control.deadline;
        {
            std::lock_guard<std::mutex> lock(async_mutex);
            async_calls.emplace(
                pending.operation_id,
                std::async(std::launch::async, [this, call, async_context]() mutable {
                    std::string ignored_error;
                    return execute_validated_call(call, async_context, ignored_error);
                }));
            async_cancellations.emplace(pending.operation_id, cancellation);
        }
        error.clear();
        return true;
    }

    bool poll_call_async(
            const agent_tool_pending_call & pending,
            bool & ready,
            agent_tool_result & result,
            std::string & error) override {
        std::lock_guard<std::mutex> lock(async_mutex);
        const auto it = async_calls.find(pending.operation_id);
        if (it == async_calls.end()) {
            error = "async tool operation is unknown";
            ready = false;
            return false;
        }
        if (it->second.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            ready = false;
            error.clear();
            return true;
        }
        ready = true;
        result = it->second.get();
        error = result.ok ? std::string() : result.raw_diagnostic;
        async_calls.erase(it);
        async_cancellations.erase(pending.operation_id);
        return true;
    }

    bool cancel_call_async(
            const agent_tool_pending_call & pending,
            std::string & error) override {
        std::lock_guard<std::mutex> lock(async_mutex);
        const auto it = async_cancellations.find(pending.operation_id);
        if (it == async_cancellations.end()) {
            error = "async tool operation is unknown";
            return false;
        }
        it->second->request_cancel("tool operation cancelled");
        error.clear();
        return true;
    }

private:
    bool reserve_call_slot(
            const agent_tool_call & call,
            std::string & error) {
        if (context.execution_control.should_stop()) {
            auto result = make_execution_control_failure_result(context, call);
            error = result.raw_diagnostic;
            return false;
        }
        auto definition_it = definitions.find(call.name);
        if (definition_it == definitions.end()) {
            error = "tool is unavailable in this runtime view";
            return false;
        }

        std::string validation_error;
        if (!validate(call, validation_error)) {
            error = validation_error;
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(state_mutex);
            if (call_count >= context.max_calls) {
                error = "tool call limit reached";
                return false;
            }
            ++call_count;
        }
        error.clear();
        return true;
    }

    agent_tool_result execute_sync(
            const agent_tool_call & call,
            std::string & error,
            bool user_review = false) {
        if (!reserve_call_slot(call, error)) {
            if (context.execution_control.should_stop()) {
                auto result = make_execution_control_failure_result(context, call);
                error = result.raw_diagnostic;
                return result;
            }
            if (definitions.find(call.name) == definitions.end()) {
                return make_failure_result(
                    call,
                    "tool_unavailable",
                    common_tool_failure_class::not_found,
                    false,
                    "The requested tool is not available in this runtime view.",
                    error);
            }
            if (error == "tool call limit reached") {
                return make_failure_result(
                    call,
                    "tool_call_limit_reached",
                    common_tool_failure_class::limit,
                    false,
                    "The runtime tool call limit has been reached.");
            }
            return make_failure_result(
                call,
                "tool.invalid_arguments",
                common_tool_failure_class::validation,
                false,
                "Tool arguments do not satisfy the registered contract.",
                error);
        }
        return execute_validated_call(call, context, error, user_review);
    }

    agent_tool_result execute_validated_call(
            const agent_tool_call & call,
            std::string & error) {
        return execute_validated_call(call, context, error);
    }

    agent_tool_result execute_validated_call(
            const agent_tool_call & call,
            const agent_tool_context & execution_context,
            std::string & error,
            bool user_review = false,
            common_tool_registry * pinned_registry = nullptr,
            const common_native_tool_bindings * pinned_bindings = nullptr) {
        if (!pinned_registry && !source_bindings.resolve_project_source && common_tool_accepts_project_source(call.name)) {
            const auto arguments = json::parse(call.arguments_json);
            if (arguments.contains("source_id") || arguments.contains("analysis_profile"))
                return make_failure_result(call, "tool.project.source_unavailable", common_tool_failure_class::policy, false,
                    "Project source selection is unavailable in this host.", "source resolver is not configured");
        }
        common_tool_registry scoped_registry;
        common_native_tool_bindings scoped_bindings;
        auto * active_registry = pinned_registry ? pinned_registry : &registry;
        const auto * active_bindings = pinned_bindings ? pinned_bindings : &source_bindings;
        if (!pinned_registry && source_bindings.resolve_project_source &&
                (call.name == "context.resolve" || call.name == "graph.source")) {
            common_project_source_request selection;
            const auto arguments = json::parse(call.arguments_json);
            if (!common_project_source_request_from_json(call.name, arguments, selection, error))
                return make_failure_result(call, "tool.project.composite_source_mismatch", common_tool_failure_class::validation, false, error, error);
            if (selection.required) {
                if (!source_bindings.resolve_project_source(selection.source_id, selection.analysis_profile, scoped_bindings, error))
                    return make_failure_result(call, "tool.project.source_unavailable", common_tool_failure_class::policy, false, error, error);
                bool needs_semantics = call.name == "graph.source" && arguments.value("source", std::string{}) == "code";
                for (const auto & child : arguments.value("sources", json::array()))
                    if (child.value("tool", std::string{}).rfind("code.", 0) == 0) needs_semantics = true;
                if (needs_semantics && scoped_bindings.project_source.value("available_analysis_profiles", json::array()).size() > 1 &&
                        scoped_bindings.project_source["analysis_profile"].is_null())
                    return make_failure_result(call, "tool.project.analysis_profile_required", common_tool_failure_class::validation, false,
                        "Select an analysis_profile from project.sources.list.", "analysis profile is ambiguous");
                scoped_bindings.resolve_project_source = {}; scoped_bindings.project_source_pinned = true;
                common_tool_adapter_result installed;
                if (!common_register_native_tool_adapters(*source_catalog, execution_context.profile_id, scoped_bindings, scoped_registry, installed, error))
                    return make_failure_result(call, "tool.project.source_binding_failed", common_tool_failure_class::execution, false, "Source tools could not be bound.", error);
                active_registry = &scoped_registry; active_bindings = &scoped_bindings;
            }
        }
        auto definition_it = definitions.find(call.name);
        if (definition_it == definitions.end()) {
            error = "tool is unavailable in this runtime view";
            return make_failure_result(
                call,
                "tool_unavailable",
                common_tool_failure_class::not_found,
                false,
                "The requested tool is not available in this runtime view.",
                error);
        }

        if (call.name == "graph.source") {
            const auto request = json::parse(call.arguments_json, nullptr, false);
            const std::string source = request.is_object() ? request.value("source", std::string{}) : std::string{};
            const std::string source_tool = source == "code" ? "code.calls" :
                source == "research" ? "visualize.research_graph" :
                source == "investigation" ? "investigate.graph.expand" : std::string{};
            // The source must be visible to the model in the same resolved view;
            // graph access never adds the source tool or app-only authority.
            const bool exposed = std::any_of(model_tool_list.begin(), model_tool_list.end(), [&](const auto & tool) {
                return tool.name == source_tool;
            });
            if (source_tool.empty() || !exposed || !is_read_only(source_tool) || registry.is_policy_gated(source_tool)) {
                error = "source graph tool is not authorized in this runtime view";
                return make_failure_result(call, "tool.graph.source_unavailable", common_tool_failure_class::policy,
                    false, "The requested source graph is unavailable in this tool profile.", error);
            }
            if (!request.contains("arguments") || !request["arguments"].is_object()) {
                error = "source arguments must be an object";
                return make_failure_result(call, "tool.graph.invalid_arguments", common_tool_failure_class::validation,
                    false, "Source graph arguments are invalid.", error);
            }
            agent_tool_call delegated{call.id, source_tool, request["arguments"].dump()};
            if (!reserve_call_slot(delegated, error)) {
                const bool limited = error == "tool call limit reached";
                return make_failure_result(call, limited ? "tool_call_limit_reached" : "tool.graph.source_rejected",
                    limited ? common_tool_failure_class::limit : common_tool_failure_class::validation,
                    false, "The source graph call could not be admitted.", error);
            }
            auto result = execute_validated_call(delegated, execution_context, error, false, active_registry, active_bindings);
            if (!result.ok) { result.tool_name = call.name; return result; }
            const auto envelope = json::parse(result.content_json, nullptr, false);
            if (!envelope.is_object() || !envelope.contains("result") || !envelope["result"].is_object()) {
                error = "source graph returned an invalid result";
                return make_failure_result(call, "tool.graph.source_invalid", common_tool_failure_class::execution,
                    false, "The source graph returned invalid data.", error);
            }
            const auto & data = envelope["result"];
            json projection = {{"source", source}, {"source_tool", source_tool}, {"data", data},
                {"epistemic_status", "source_reported"}, {"persisted", false},
                {"limitations", json::array({"Source data is not merged into the saved project graph."})}};
            if (data.contains("visualization")) projection["visualization"] = data["visualization"];
            if (source == "investigation" && data.contains("nodes") && data["nodes"].is_array() &&
                    data.contains("edges") && data["edges"].is_array()) {
                common_agent_visualization_relationship graph;
                graph.title = "Investigation relationships";
                graph.data_revision = std::to_string(data.value("case_revision", uint64_t(0)));
                graph.truncated = data.value("truncated", false); graph.complete = false;
                graph.limitations.push_back("A bounded case graph does not establish complete coverage of the underlying activity.");
                if (data.contains("limitations") && data["limitations"].is_array())
                    for (const auto & limitation : data["limitations"]) if (limitation.is_string()) graph.limitations.push_back(limitation.get<std::string>());
                for (const auto & node : data["nodes"]) graph.nodes.push_back({node.value("id", std::string{}), node.value("label", std::string{}), "investigation_entity"});
                for (const auto & edge : data["edges"]) graph.edges.push_back({edge.value("id", std::string{}), edge.value("source", std::string{}),
                    edge.value("target", std::string{}), edge.value("classification", std::string{}), true, "investigation_relation",
                    edge.value("evidence_refs", std::vector<std::string>{})});
                std::string graph_error;
                if (!common_agent_visualization_relationship_validate(graph, graph_error)) {
                    error = graph_error;
                    return make_failure_result(call, "tool.graph.source_invalid", common_tool_failure_class::execution,
                        false, "The investigation graph projection is invalid.", error);
                }
                projection["visualization"] = common_agent_visualization_relationship_to_json(graph);
            }
            if (projection.dump().size() > effective_result_limit(execution_context, definition_it->second)) {
                error = "source graph projection exceeded the result limit";
                return make_failure_result(call, "tool.graph.source_limit", common_tool_failure_class::limit,
                    false, "The source graph projection is too large.", error);
            }
            error.clear();
            return make_agent_tool_json_success_result(call, projection.dump(), "Authorized source graph observation.",
                std::move(result.resource_refs), std::move(result.dataset_refs));
        }

        auto registry_arguments = call.arguments_json;
        json context_request;
        if (call.name == "context.resolve") {
            context_request = json::parse(call.arguments_json);
            auto base = context_request;
            base.erase("sources");
            registry_arguments = base.dump();
        }
        if (pinned_registry || active_registry == &scoped_registry) {
            auto arguments = json::parse(registry_arguments);
            arguments.erase("source_id"); arguments.erase("analysis_profile");
            registry_arguments = arguments.dump();
        }
        const auto started_at = std::chrono::steady_clock::now();
        auto execution = [&]() {
            if (call.name == "interaction.request" && definition_it->second.executor_id == "builtin.interaction.request") {
                std::string normalized, validation;
                if (!active_registry->normalize_and_validate({call.name, registry_arguments}, normalized, validation))
                    return common_tool_execution_result::failure("tool.interaction.invalid_arguments", common_tool_failure_class::validation, false, validation);
                return common_agent_request_native_interaction(execution_context.execution_control.interaction, normalized);
            }
            return user_review && call.name == "investigate.association.review"
                ? user_review_registry.execute({call.name,call.arguments_json})
                : active_registry->execute({call.name, registry_arguments});
        }();
        if (execution.ok && (call.name == "graph.get" || call.name == "graph.find" || call.name == "graph.search" || call.name == "graph.expand" || call.name == "context.resolve")) {
            auto data = json::parse(execution.output, nullptr, false);
            if (data.is_object()) {
                std::vector<std::string> readable;
                for (const auto & tool : model_tool_list)
                    if (is_read_only(tool.name) && !registry.is_policy_gated(tool.name)) readable.push_back(tool.name);
                common_context_graph_check_sources(data, *active_bindings, readable);
                execution.output = data.dump();
            }
        }
        if (execution.ok && call.name == "context.resolve") {
            auto data = json::parse(execution.output);
            if (!active_bindings->project_source.is_null()) data["project_source"] = active_bindings->project_source;
            const size_t budget = context_request.value("budget_chars", size_t(6000));
            data["requested_sources"] = context_request.value("sources", json::array()).size();
            data["omitted_sections"] = 0;
            data["truncation_reasons"] = json::array();
            if(data.value("truncated",false)) data["truncation_reasons"].push_back("graph_projection_partial");
            for (const auto & source : context_request.value("sources", json::array())) {
                const auto name = source.value("tool", std::string{});
                json section = {{"tool", name}, {"status", "unavailable"}, {"epistemic_status", "source_reported"}};
                std::vector<common_runtime_resource_ref> resource_refs;
                std::vector<common_agent_dataset_ref> dataset_refs;
                const bool exposed = std::any_of(model_tool_list.begin(), model_tool_list.end(),
                    [&](const auto & tool) { return tool.name == name; });
                const std::set<std::string> supported = {"graph.get", "graph.search", "memory.search", "memory.get",
                    "repository.read", "code.symbols", "plan.get", "resource.inspect", "resource.read"};
                if (!supported.count(name) || !exposed || !is_read_only(name) || registry.is_policy_gated(name)) {
                    section["reason"] = "source_not_authorized_in_view";
                } else if (execution_context.execution_control.should_stop() ||
                        (effective_timeout_ms(execution_context, definition_it->second) > 0 &&
                        std::chrono::steady_clock::now() - started_at >= std::chrono::milliseconds(effective_timeout_ms(execution_context, definition_it->second)))) {
                    section["reason"] = "execution_budget_exhausted";
                } else {
                    agent_tool_call delegated{call.id + ":context:" + std::to_string(data["sections"].size()), name, source["arguments"].dump()};
                    std::string delegated_error;
                    if (!reserve_call_slot(delegated, delegated_error)) {
                        section["reason"] = "source_validation_or_call_budget";
                    } else {
                        auto observed = execute_validated_call(delegated, execution_context, delegated_error, false, active_registry, active_bindings);
                        section["status"] = observed.ok ? "observed" : "failed";
                        section["call_id"] = delegated.id;
                        if (observed.ok) {
                            resource_refs = observed.resource_refs;
                            dataset_refs = observed.dataset_refs;
                            auto envelope = json::parse(observed.content_json, nullptr, false);
                            if (envelope.is_object() && envelope.contains("result")) section["data"] = envelope["result"];
                            else { section["status"] = "failed"; section["reason"] = "invalid_source_result"; }
                        } else section["reason"] = observed.failure_code;
                    }
                }
                // Explicitly requested evidence takes priority over automatic graph expansion.
                while(data.dump().size()+section.dump().size()+2>budget && !data["edges"].empty()) {
                    data["edges"].erase(data["edges"].end()-1);data["truncated"]=true;
                }
                while(data.dump().size()+section.dump().size()+2>budget && !data["nodes"].empty()) {
                    data["nodes"].erase(data["nodes"].end()-1);data["truncated"]=true;
                }
                // Keep an explicit gap and issued read references for the full evidence.
                if(data.dump().size()+section.dump().size()+2>budget && name=="repository.read" &&
                        section.contains("data") && section["data"].contains("lines")) {
                    const auto original=section["data"];
                    json preview={{"path",original.value("path",json{})},{"sha256",original.value("sha256",json{})},
                        {"read_ref",original.value("read_ref",json{})},{"lines",original["lines"]},
                        {"complete",false},{"has_more",true},{"projection","whole_line_preview"}};
                    section["data"]=preview;
                    while(!section["data"]["lines"].empty() && data.dump().size()+section.dump().size()+100>budget)
                        section["data"]["lines"].erase(section["data"]["lines"].end()-1);
                    if(!section["data"]["lines"].empty()) {
                        const bool more=section["data"]["lines"].size()<original["lines"].size() || original.value("has_more",false);
                        section["data"]["has_more"]=more;
                        section["data"]["complete"]=!more && original.value("complete",false);
                        section["data"]["next_start_line"]=more?json(section["data"]["lines"].back()["line"].get<size_t>()+1):json(nullptr);
                        data["truncated"]=true;data["truncation_reasons"].push_back("requested_source_preview");
                    } else section["data"]=original;
                }
                if (data.dump().size() + section.dump().size() + 2 > budget) {
                    section["read_refs"]=json::array();
                    for(const auto & ref:resource_refs) section["read_refs"].push_back(ref.uri);
                    if(section.contains("data") && section["data"].is_object() && section["data"].contains("read_ref") &&
                            section["data"]["read_ref"].is_string()) section["read_refs"].push_back(section["data"]["read_ref"]);
                    section.erase("data"); section["status"] = "omitted"; section["reason"] = "output_budget";
                    data["truncation_reasons"].push_back("requested_source_output_budget");
                    data["truncated"] = true;
                }
                if (section.contains("data") || section.contains("read_refs")) {
                    execution.resource_refs.insert(execution.resource_refs.end(), resource_refs.begin(), resource_refs.end());
                    execution.dataset_refs.insert(execution.dataset_refs.end(), dataset_refs.begin(), dataset_refs.end());
                }
                if (section.value("status",std::string{})=="omitted") data["omitted_sections"] = data["omitted_sections"].get<size_t>() + 1;
                data["sections"].push_back(std::move(section));
            }
            while (data.dump().size() > budget && !data["edges"].empty()) { data["edges"].erase(data["edges"].end() - 1); data["truncated"] = true; }
            while (data.dump().size() > budget && !data["nodes"].empty()) { data["nodes"].erase(data["nodes"].end() - 1); data["truncated"] = true; }
            while (data.dump().size() > budget && !data["sections"].empty()) { const bool counted=data["sections"].back().value("status",std::string{})=="omitted"; data["sections"].erase(data["sections"].end() - 1); data["truncated"] = true; if (!counted) data["omitted_sections"] = data["omitted_sections"].get<size_t>() + 1; }
            if (data.dump().size() > budget) {
                return make_failure_result(call, "tool.context.output_budget", common_tool_failure_class::limit,
                    false, "Context metadata exceeds budget_chars; increase the budget.",
                    "Mandatory context metadata exceeded the requested serialized output budget.");
            }
            execution.output = data.dump();
        }
        if (execution.ok && call.name != "context.resolve" && !active_bindings->project_source.is_null()) {
            auto output = json::parse(execution.output, nullptr, false);
            if (output.is_object()) { output["project_source"] = active_bindings->project_source; execution.output = output.dump(); }
        }
        if (execution_context.execution_control.should_stop()) {
            auto result = make_execution_control_failure_result(execution_context, call);
            error = result.raw_diagnostic;
            return result;
        }
        const uint32_t timeout_ms = effective_timeout_ms(execution_context, definition_it->second);
        const auto elapsed_ms = (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started_at).count();
        if (timeout_ms > 0 && elapsed_ms > timeout_ms) {
            error = "tool execution exceeded timeout";
            return make_failure_result(
                call,
                "tool_call_timeout",
                common_tool_failure_class::timeout,
                false,
                "The tool call exceeded the configured timeout.",
                error);
        }
        auto result = normalize_execution_result(execution_context, definition_it->second, call, execution);
        // Retain original accepted bytes independently of the model projection.
        if (call.name != "resource.read" && execution.output.size() > 4096 &&
                execution.output.size() <= effective_result_limit(execution_context, definition_it->second)) {
            auto payload = json::parse(result.content_json, nullptr, false);
            if (payload.is_object() && active_bindings->resource_runtime.store) {
                agent_resource_put_request put;
                put.name = call.name + "-full-result";
                put.mime_type = json::parse(execution.output, nullptr, false).is_discarded()
                    ? "text/plain" : "application/json";
                put.text = execution.output;
                put.scope = active_bindings->resource_runtime.project_id.empty()
                    ? common_runtime_resource_scope::session : common_runtime_resource_scope::project;
                put.source_provider = "native";
                put.source_tool = call.name;
                apply_agent_resource_runtime(active_bindings->resource_runtime, put);
                agent_resource_descriptor retained;
                std::string retention_error;
                if (active_bindings->resource_runtime.store->put_text(put, retained, retention_error)) {
                    result.resource_refs.push_back({retained.uri, retained.name, retained.mime_type});
                    payload["full_result_ref"] = retained.uri;
                    payload["full_result_bytes"] = execution.output.size();
                } else {
                    payload["full_result_retention"] = "failed";
                }
                result.content_json = payload.dump();
            }
        }
        error = result.ok ? std::string() : result.raw_diagnostic;
        return result;
    }
    agent_tool_context context;
    common_native_tool_bindings source_bindings;
    std::shared_ptr<const common_tool_catalog> source_catalog;
    common_tool_registry registry;
    common_tool_registry user_review_registry;
    std::vector<common_chat_tool> chat_tool_list;
    std::vector<common_chat_tool> model_tool_list;
    std::vector<common_chat_tool> app_only_tool_list;
    std::map<std::string, common_tool_definition> definitions;
    size_t call_count = 0;
    mutable std::mutex state_mutex;
    mutable std::mutex async_mutex;
    std::map<std::string, std::future<agent_tool_result>> async_calls;
    std::map<std::string, std::shared_ptr<common_agent_runtime_cancellation_state>> async_cancellations;
    std::atomic<uint64_t> next_async_operation_id = 0;
};

class mcp_agent_tool_view : public agent_tool_view {
public:
    mcp_agent_tool_view(
            agent_tool_context context,
            agent_mcp_tool_client & client,
            std::vector<common_chat_tool> chat_tools,
            std::vector<common_chat_tool> app_tools,
            std::map<std::string, mcp_agent_tool_definition> definitions,
            mcp_agent_tool_provider::plan_validator validator,
            std::string learning_provider_kind)
        : context(std::move(context))
        , client(client)
        , chat_tool_list(std::move(chat_tools))
        , app_tool_list(std::move(app_tools))
        , definitions(std::move(definitions))
        , validator(std::move(validator))
        , learning_provider_kind(std::move(learning_provider_kind)) {}

    const std::vector<common_chat_tool> & chat_tools() const override {
        return chat_tool_list;
    }

    std::vector<std::string> additional_tool_families(const std::string & name) const override {
        if (!exposes_tool(name)) return {};
        const auto it = definitions.find(name);
        return it == definitions.end() ? std::vector<std::string>{} : it->second.additional_families;
    }

    const std::vector<common_chat_tool> & app_tools() const override {
        return app_tool_list;
    }

    bool describe_tool_dataflow(
            const std::string & name,
            common_plan_tool_dataflow_contract & contract,
            std::string & error) const override {
        const auto it = definitions.find(name);
        if (it == definitions.end()) { error.clear(); return false; }
        return common_plan_dataflow_contract_from_schemas(
            name,
            it->second.input_schema_json,
            it->second.result_schema_json,
            contract,
            error);
    }

    bool validate_plan(const common_plan_state & plan, std::string & error) const override {
        return !validator || validator(plan, error);
    }

    bool exposes_tool(const std::string & name) const override {
        return std::any_of(chat_tool_list.begin(), chat_tool_list.end(), [&](const common_chat_tool & tool) {
            return tool.name == name;
        });
    }

    bool is_read_only(const std::string & name) const override {
        if (!exposes_tool(name)) return false;
        auto it = definitions.find(name);
        return it != definitions.end() && it->second.read_only;
    }

    bool is_mcp_app_read_only(const std::string & name) const override {
        auto it = definitions.find(name);
        return it != definitions.end() && it->second.app_read_only_authorized &&
            std::find(it->second.ui_visibility.begin(), it->second.ui_visibility.end(), "app") !=
                it->second.ui_visibility.end();
    }

    bool is_web_read_only(const std::string & name) const override {
        if (!exposes_tool(name)) return false;
        const auto it = definitions.find(name);
        return it != definitions.end() && it->second.app_read_only_authorized;
    }

    bool app_tool_provenance(
            const std::string & name,
            std::string & provider_id,
            std::string & server_tool_name) const override {
        const auto it = definitions.find(name);
        if (it == definitions.end() || std::find(it->second.ui_visibility.begin(),
                it->second.ui_visibility.end(), "app") == it->second.ui_visibility.end()) return false;
        provider_id = it->second.provider_id;
        server_tool_name = it->second.name;
        return true;
    }

    bool is_policy_gated(const std::string & name) const override {
        if (!exposes_tool(name)) return false;
        auto it = definitions.find(name);
        return it != definitions.end() &&
            !it->second.read_only &&
            it->second.requires_confirmation;
    }

    common_learning_tool_metadata learning_metadata(const std::string & name) const override {
        if (!exposes_tool(name)) return {};
        const auto it = definitions.find(name);
        if (it == definitions.end()) return {};
        auto family = common_agent_tool_family_name(name);
        // Some existing MCP integrations expose names as provider_tool rather
        // than provider.tool. In that legacy shape the provider id is the
        // host-known family; arbitrary name parsing would be a guess.
        if (family == "utility" && name.find('.') == std::string::npos &&
                !it->second.provider_id.empty()) {
            family = it->second.provider_id;
        }
        return {std::move(family), learning_provider_kind};
    }

    bool validate(const agent_tool_call & call, std::string & error) const override {
        if (!exposes_tool(call.name)) {
            error = "tool is unavailable in the model-facing MCP view";
            return false;
        }
        auto it = definitions.find(call.name);
        if (it == definitions.end()) {
            error = "tool is unavailable in this MCP runtime view";
            return false;
        }

        std::string normalized_arguments;
        if (!normalize_arguments(call, it->second, normalized_arguments, error)) {
            return false;
        }

        error.clear();
        return true;
    }

    agent_tool_result call(
            const agent_tool_call & call,
            std::string & error) override {
        return execute_sync(call, error);
    }

    bool read_mcp_app_resource(
            const std::string & tool_name,
            const std::string & uri,
            agent_tool_result & result,
            std::string & error) override {
        const auto it = definitions.find(tool_name);
        if (it == definitions.end() || it->second.ui_resource_uri.empty() ||
                it->second.ui_resource_uri != uri ||
                std::find(it->second.ui_visibility.begin(), it->second.ui_visibility.end(), "app") == it->second.ui_visibility.end()) {
            error = "MCP App resource is not linked to this exposed tool";
            return false;
        }
        mcp_agent_resource_read_result read;
        if (!client.read_resource(uri, read, error)) return false;
        json payload = {
            {"uri", read.resource.uri},
            {"name", read.resource.name},
            {"mime_type", read.resource.mime_type},
        };
        if (!read.text_content.empty()) payload["text"] = read.text_content;
        if (!read.blob_content_base64.empty()) payload["blob_base64"] = read.blob_content_base64;
        if (!read.ui_metadata_json.empty()) {
            const auto metadata = json::parse(read.ui_metadata_json, nullptr, false);
            if (metadata.is_object()) payload["_meta"] = metadata;
        }
        result = {};
        result.ok = true;
        result.tool_name = tool_name;
        result.content_json = payload.dump();
        result.content_summary = "MCP App UI resource loaded";
        error.clear();
        return true;
    }

    bool call_mcp_app_tool(
            const std::string & app_tool_name,
            const agent_tool_call & call,
            agent_tool_result & result,
            std::string & error) override {
        const auto app_it = definitions.find(app_tool_name);
        auto it = definitions.end();
        if (app_it != definitions.end()) {
            // MCP Apps speak the upstream server's tool name. Resolve that
            // name first, only within the provider that owns this app.
            it = std::find_if(definitions.begin(), definitions.end(), [&](const auto & entry) {
                return entry.second.provider_id == app_it->second.provider_id && entry.second.name == call.name;
            });
            if (it == definitions.end()) {
                const auto exposed = definitions.find(call.name);
                if (exposed != definitions.end() && exposed->second.provider_id == app_it->second.provider_id) it = exposed;
            }
        }
        if (app_it == definitions.end() || app_it->second.ui_resource_uri.empty() ||
                std::find(app_it->second.ui_visibility.begin(), app_it->second.ui_visibility.end(), "app") == app_it->second.ui_visibility.end() ||
                it == definitions.end() || it->second.provider_id != app_it->second.provider_id ||
                !it->second.app_read_only_authorized ||
                it->second.requires_confirmation || it->second.writes_memory || it->second.writes_plan ||
                std::find(it->second.ui_visibility.begin(), it->second.ui_visibility.end(), "app") == it->second.ui_visibility.end()) {
            error = "MCP App may call only a host-authorized read-only tool from its owning provider";
            return false;
        }
        agent_tool_call exposed_call = call;
        exposed_call.name = it->first;
        result = execute_sync(exposed_call, error, true);
        return result.ok;
    }

    bool supports_async_call(const std::string & name) const override {
        return exposes_tool(name) && tool_async_enabled(context, name);
    }

    bool begin_call_async(
            const agent_tool_call & call,
            agent_tool_pending_call & pending,
            std::string & error) override {
        if (!supports_async_call(call.name)) {
            error = "tool is not configured for asynchronous execution in this MCP runtime view";
            return false;
        }
        if (!reserve_call_slot(call, error)) {
            return false;
        }

        pending = {};
        pending.kind = common_runtime_operation_kind::tool;
        pending.subject_name = call.name;
        pending.operation_id = "mcp-tool-op-" + std::to_string(++next_async_operation_id);
        const auto cancellation = std::make_shared<common_agent_runtime_cancellation_state>();
        agent_tool_context async_context = context;
        async_context.execution_control.cancellation = cancellation;
        async_context.execution_control.deadline = effective_async_deadline(
            context,
            context.default_timeout_ms);
        pending.deadline = *async_context.execution_control.deadline;
        {
            std::lock_guard<std::mutex> lock(async_mutex);
            async_calls.emplace(
                pending.operation_id,
                std::async(std::launch::async, [this, call, async_context]() mutable {
                    std::string ignored_error;
                    return execute_validated_call(call, async_context, ignored_error);
                }));
            async_cancellations.emplace(pending.operation_id, cancellation);
        }
        error.clear();
        return true;
    }

    bool poll_call_async(
            const agent_tool_pending_call & pending,
            bool & ready,
            agent_tool_result & result,
            std::string & error) override {
        std::lock_guard<std::mutex> lock(async_mutex);
        const auto it = async_calls.find(pending.operation_id);
        if (it == async_calls.end()) {
            error = "async MCP tool operation is unknown";
            ready = false;
            return false;
        }
        if (it->second.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
            ready = false;
            error.clear();
            return true;
        }
        ready = true;
        result = it->second.get();
        error = result.ok ? std::string() : result.raw_diagnostic;
        async_calls.erase(it);
        async_cancellations.erase(pending.operation_id);
        return true;
    }

    bool cancel_call_async(
            const agent_tool_pending_call & pending,
            std::string & error) override {
        std::lock_guard<std::mutex> lock(async_mutex);
        const auto it = async_cancellations.find(pending.operation_id);
        if (it == async_cancellations.end()) {
            error = "async MCP tool operation is unknown";
            return false;
        }
        it->second->request_cancel("MCP tool operation cancelled");
        error.clear();
        return true;
    }

private:
    bool reserve_call_slot(
            const agent_tool_call & call,
            std::string & error,
            bool app_call = false) {
        if (context.execution_control.should_stop()) {
            auto result = make_execution_control_failure_result(context, call);
            error = result.raw_diagnostic;
            return false;
        }
        auto it = definitions.find(call.name);
        if (it == definitions.end()) {
            error = "tool is unavailable in this MCP runtime view";
            return false;
        }

        std::string validation_error;
        const bool valid = app_call ? validate_app_call(call, validation_error) : validate(call, validation_error);
        if (!valid) {
            error = validation_error;
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(state_mutex);
            if (call_count >= context.max_calls) {
                error = "tool call limit reached";
                return false;
            }
            ++call_count;
        }
        error.clear();
        return true;
    }

    agent_tool_result execute_sync(
            const agent_tool_call & call,
            std::string & error,
            bool app_call = false) {
        if (!reserve_call_slot(call, error, app_call)) {
            if (context.execution_control.should_stop()) {
                auto result = make_execution_control_failure_result(context, call);
                error = result.raw_diagnostic;
                return result;
            }
            if (definitions.find(call.name) == definitions.end()) {
                return make_failure_result(
                    call,
                    "tool_unavailable",
                    common_tool_failure_class::not_found,
                    false,
                    "The requested tool is not available in this MCP runtime view.",
                    error);
            }
            if (error == "tool call limit reached") {
                return make_failure_result(
                    call,
                    "tool_call_limit_reached",
                    common_tool_failure_class::limit,
                    false,
                    "The runtime tool call limit has been reached.");
            }
            return make_failure_result(
                call,
                "tool.invalid_arguments",
                common_tool_failure_class::validation,
                false,
                "Tool arguments do not satisfy the MCP tool contract.",
                error);
        }
        return execute_validated_call(call, error);
    }

    agent_tool_result execute_validated_call(
            const agent_tool_call & call,
            std::string & error) {
        return execute_validated_call(call, context, error);
    }

    agent_tool_result execute_validated_call(
            const agent_tool_call & call,
            const agent_tool_context & execution_context,
            std::string & error) {
        auto it = definitions.find(call.name);
        if (it == definitions.end()) {
            error = "tool is unavailable in this MCP runtime view";
            return make_failure_result(
                call,
                "tool_unavailable",
                common_tool_failure_class::not_found,
                false,
                "The requested tool is not available in this MCP runtime view.",
                error);
        }

        const auto started_at = std::chrono::steady_clock::now();
        mcp_agent_tool_call_result execution;
        std::string normalized_arguments;
        if (!normalize_arguments(call, it->second, normalized_arguments, error)) {
            return make_failure_result(
                call,
                "tool.invalid_arguments",
                common_tool_failure_class::validation,
                false,
                "MCP tool arguments do not satisfy the registered contract.",
                error);
        }
        if (!client.call_agent_tool(execution_context, it->second, call,
                normalized_arguments, execution, error)) {
            if (execution_context.execution_control.should_stop()) {
                auto result = make_execution_control_failure_result(execution_context, call);
                error = result.raw_diagnostic;
                return result;
            }
            return make_failure_result(
                call,
                "mcp.call_failed",
                common_tool_failure_class::execution,
                false,
                "The MCP tool client failed to execute the requested tool.",
                error);
        }
        if (execution_context.execution_control.should_stop()) {
            auto result = make_execution_control_failure_result(execution_context, call);
            error = result.raw_diagnostic;
            return result;
        }
        const auto elapsed_ms = (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started_at).count();
        if (execution_context.default_timeout_ms > 0 && elapsed_ms > execution_context.default_timeout_ms) {
            error = "MCP tool execution exceeded timeout";
            return make_failure_result(
                call,
                "mcp.tool_timeout",
                common_tool_failure_class::timeout,
                false,
                "The MCP tool call exceeded the configured timeout.",
                error);
        }

        const size_t result_limit = std::min(
            execution_context.default_max_result_bytes,
            it->second.max_result_bytes);
        auto result = normalize_mcp_execution_result(call, execution, result_limit);
        error = result.ok ? std::string() : result.raw_diagnostic;
        return result;
    }

    bool normalize_arguments(
            const agent_tool_call & call,
            const mcp_agent_tool_definition & definition,
            std::string & normalized_arguments,
            std::string & error) const {
        return common_schema_normalize_and_validate_object(
            call.arguments_json,
            definition.input_schema_json,
            normalized_arguments,
                error);
    }

    bool validate_app_call(const agent_tool_call & call, std::string & error) const {
        const auto it = definitions.find(call.name);
        if (it == definitions.end()) {
            error = "tool is unavailable in this provider's MCP App view";
            return false;
        }
        std::string normalized;
        return normalize_arguments(call, it->second, normalized, error);
    }
    agent_tool_context context;
    agent_mcp_tool_client & client;
    std::vector<common_chat_tool> chat_tool_list;
    std::vector<common_chat_tool> app_tool_list;
    std::map<std::string, mcp_agent_tool_definition> definitions;
    mcp_agent_tool_provider::plan_validator validator;
    std::string learning_provider_kind;
    size_t call_count = 0;
    mutable std::mutex state_mutex;
    mutable std::mutex async_mutex;
    std::map<std::string, std::future<agent_tool_result>> async_calls;
    std::map<std::string, std::shared_ptr<common_agent_runtime_cancellation_state>> async_cancellations;
    std::atomic<uint64_t> next_async_operation_id = 0;
};

class composite_agent_tool_view : public agent_tool_view {
public:
    composite_agent_tool_view(
            std::vector<std::unique_ptr<agent_tool_view>> views,
            std::vector<common_chat_tool> chat_tools,
            std::vector<common_chat_tool> app_tools,
            std::map<std::string, size_t> tool_owners,
            std::map<std::string, size_t> app_owners)
        : views(std::move(views))
        , chat_tool_list(std::move(chat_tools))
        , app_tool_list(std::move(app_tools))
        , tool_owners(std::move(tool_owners))
        , app_owners(std::move(app_owners)) {}

    const std::vector<common_chat_tool> & chat_tools() const override {
        return chat_tool_list;
    }

    std::vector<std::string> additional_tool_families(const std::string & name) const override {
        const auto * view = find_owner(name);
        return view ? view->additional_tool_families(name) : std::vector<std::string>{};
    }

    const std::vector<common_chat_tool> & app_tools() const override {
        return app_tool_list;
    }

    bool describe_tool_dataflow(
            const std::string & name,
            common_plan_tool_dataflow_contract & contract,
            std::string & error) const override {
        const auto * view = find_owner(name);
        return view != nullptr && view->describe_tool_dataflow(name, contract, error);
    }

    bool validate_plan(const common_plan_state & plan, std::string & error) const override {
        for (const auto & view : views) {
            if (!view->validate_plan(plan, error)) return false;
        }
        error.clear();
        return true;
    }

    common_agent_tool_repair_context make_repair_context(
            const std::string & name,
            const std::string & arguments_json,
            const std::string & validation_error) const override {
        const auto * view = find_owner(name);
        if (view != nullptr) return view->make_repair_context(name, arguments_json, validation_error);
        common_agent_tool_repair_context result;
        result.tool_name = name;
        result.validation_error = validation_error;
        return result;
    }

    bool exposes_tool(const std::string & name) const override {
        return tool_owners.find(name) != tool_owners.end();
    }

    bool is_read_only(const std::string & name) const override {
        const auto * view = find_owner(name);
        return view != nullptr && view->is_read_only(name);
    }

    bool is_policy_gated(const std::string & name) const override {
        const auto * view = find_owner(name);
        return view != nullptr && view->is_policy_gated(name);
    }

    bool is_mcp_app_read_only(const std::string & name) const override {
        const auto * view = find_app_owner(name);
        return view != nullptr && view->is_mcp_app_read_only(name);
    }

    bool is_mcp_app_write_authorized(const std::string & name) const override {
        const auto * view = find_app_owner(name);
        return view != nullptr && view->is_mcp_app_write_authorized(name);
    }

    bool is_web_read_only(const std::string & name) const override {
        const auto * view = find_owner(name);
        return view != nullptr && view->is_web_read_only(name);
    }

    bool app_tool_provenance(
            const std::string & name,
            std::string & provider_id,
            std::string & server_tool_name) const override {
        const auto * view = find_app_owner(name);
        return view != nullptr && view->app_tool_provenance(name, provider_id, server_tool_name);
    }

    common_learning_tool_metadata learning_metadata(const std::string & name) const override {
        const auto * view = find_owner(name);
        return view != nullptr ? view->learning_metadata(name) : common_learning_tool_metadata{};
    }

    bool validate(const agent_tool_call & call, std::string & error) const override {
        const auto * view = find_owner(call.name);
        if (view == nullptr) {
            error = "tool is unavailable in this composite runtime view";
            return false;
        }
        return view->validate(call, error);
    }

    agent_tool_result call(
            const agent_tool_call & call,
            std::string & error) override {
        auto * view = find_owner(call.name);
        if (view == nullptr) {
            error = "tool is unavailable in this composite runtime view";
            return make_failure_result(
                call,
                "tool_unavailable",
                common_tool_failure_class::not_found,
                false,
                "The requested tool is not available in this runtime view.",
                error);
        }
        return view->call(call, error);
    }

    bool read_mcp_app_resource(
            const std::string & tool_name,
            const std::string & uri,
            agent_tool_result & result,
            std::string & error) override {
        auto * view = find_app_owner(tool_name);
        if (view == nullptr) {
            error = "MCP App owner is unavailable in this tool view";
            return false;
        }
        return view->read_mcp_app_resource(tool_name, uri, result, error);
    }

    bool call_mcp_app_tool(
            const std::string & app_tool_name,
            const agent_tool_call & call,
            agent_tool_result & result,
            std::string & error) override {
        const auto * app_view = find_app_owner(app_tool_name);
        auto * view = const_cast<agent_tool_view *>(app_view);
        if (view == nullptr) {
            error = "MCP App owner is unavailable in this tool view";
            return false;
        }
        return view->call_mcp_app_tool(app_tool_name, call, result, error);
    }

    bool supports_async_call(const std::string & name) const override {
        const auto * view = find_owner(name);
        return view != nullptr && view->supports_async_call(name);
    }

    bool begin_call_async(
            const agent_tool_call & call,
            agent_tool_pending_call & pending,
            std::string & error) override {
        auto * view = find_owner(call.name);
        if (view == nullptr) {
            error = "tool is unavailable in this composite runtime view";
            return false;
        }
        return view->begin_call_async(call, pending, error);
    }

    bool poll_call_async(
            const agent_tool_pending_call & pending,
            bool & ready,
            agent_tool_result & result,
            std::string & error) override {
        auto * view = find_owner(pending.subject_name);
        if (view == nullptr) {
            error = "tool is unavailable in this composite runtime view";
            ready = false;
            return false;
        }
        return view->poll_call_async(pending, ready, result, error);
    }

    bool cancel_call_async(
            const agent_tool_pending_call & pending,
            std::string & error) override {
        auto * view = find_owner(pending.subject_name);
        if (view == nullptr) {
            error = "tool is unavailable in this composite runtime view";
            return false;
        }
        return view->cancel_call_async(pending, error);
    }

private:
    const agent_tool_view * find_app_owner(const std::string & name) const {
        const auto it = app_owners.find(name);
        if (it == app_owners.end() || it->second >= views.size()) return nullptr;
        return views[it->second].get();
    }

    agent_tool_view * find_app_owner(const std::string & name) {
        const auto it = app_owners.find(name);
        if (it == app_owners.end() || it->second >= views.size()) return nullptr;
        return views[it->second].get();
    }

    const agent_tool_view * find_owner(const std::string & name) const {
        const auto it = tool_owners.find(name);
        if (it == tool_owners.end() || it->second >= views.size()) {
            return nullptr;
        }
        return views[it->second].get();
    }

    agent_tool_view * find_owner(const std::string & name) {
        const auto it = tool_owners.find(name);
        if (it == tool_owners.end() || it->second >= views.size()) {
            return nullptr;
        }
        return views[it->second].get();
    }

    std::vector<std::unique_ptr<agent_tool_view>> views;
    std::vector<common_chat_tool> chat_tool_list;
    std::vector<common_chat_tool> app_tool_list;
    std::map<std::string, size_t> tool_owners;
    std::map<std::string, size_t> app_owners;
};

} // namespace

common_agent_tool_repair_context agent_tool_view::make_repair_context(
        const std::string & name,
        const std::string &,
        const std::string & validation_error) const {
    common_agent_tool_repair_context result;
    result.tool_name = name;
    result.validation_error = validation_error;
    for (const auto & tool : chat_tools()) {
        if (tool.name == name) {
            result.available_tools.push_back(tool.name);
            fill_repair_skeleton(result, tool.parameters);
            result.compact_contract = tool.description;
        }
    }
    std::sort(result.available_tools.begin(), result.available_tools.end());
    return result;
}

native_agent_tool_provider::native_agent_tool_provider(
        const common_tool_catalog & catalog,
        binding_factory make_bindings)
    : catalog(catalog)
    , make_bindings(std::move(make_bindings)) {}

std::unique_ptr<agent_tool_view> native_agent_tool_provider::resolve_tools(
        const agent_tool_context & requested_context,
        std::string & error) {
    auto context = requested_context;
    if (!context.profile_snapshot) {
        common_tool_profile_snapshot profile;
        if (!catalog.resolve_profile(context.profile_id, profile, error)) return nullptr;
        context.profile_snapshot = std::make_shared<const common_tool_profile_snapshot>(std::move(profile));
    }
    common_native_tool_bindings bindings;
    if (make_bindings && !make_bindings(context, bindings, error)) {
        return nullptr;
    }
    bindings.template_libraries = context.template_libraries;
    for (const auto & review : context.profile_snapshot->operation_reviews) {
        if (int(common_agent_operation_review_policy(context.profile_snapshot->operation_reviews, review.first)) >
                int(common_agent_operation_review_policy(bindings.operation_reviews, review.first)))
            bindings.operation_reviews[review.first] = review.second;
    }
    auto effective_profile = *context.profile_snapshot;
    effective_profile.operation_reviews = bindings.operation_reviews;
    context.profile_snapshot = std::make_shared<const common_tool_profile_snapshot>(std::move(effective_profile));
    auto available_tools = std::make_shared<std::set<std::string>>();
    bindings.tool_available = [available_tools](const std::string & name) { return available_tools->count(name) != 0; };
    const auto bind_review = [policy = bindings.operation_reviews, profile_id = context.profile_id,
            writes = context.allow_policy_gated_writes, state = context.execution_control.interaction,
            tool_available = bindings.tool_available,
            control = context.execution_control](common_native_tool_bindings & resolved) {
        resolved.tool_available = tool_available;
        for (const auto & review : policy) {
            if (int(common_agent_operation_review_policy(policy, review.first)) >
                    int(common_agent_operation_review_policy(resolved.operation_reviews, review.first)))
                resolved.operation_reviews[review.first] = review.second;
        }
        resolved.operation_review_policy_id = profile_id + ":" + nlohmann::ordered_json(resolved.operation_reviews).dump() + (writes ? ":writes" : ":read-only");
        resolved.operation_review_state = state;
        const auto existing_dispatch = resolved.operation_dispatch_allowed;
        resolved.operation_dispatch_allowed = [control, existing_dispatch] {
            return !control.should_stop() && (!existing_dispatch || existing_dispatch());
        };
    };
    bind_review(bindings);
    if (bindings.resolve_project_source) {
        const auto resolve_source = bindings.resolve_project_source;
        bindings.resolve_project_source = [resolve_source, bind_review](const auto & id, const auto & profile, auto & resolved, auto & e) {
            if (!resolve_source(id, profile, resolved, e)) return false;
            bind_review(resolved); return true;
        };
    }

    // Binding factories cannot accidentally grant model calls review authority.
    bindings.investigation_reviewer_id.clear();
    common_tool_registry registry;
    common_tool_adapter_result adapter_result;
    if (!common_register_native_tool_adapters(
            catalog,
            context.profile_id,
            bindings,
            registry,
            adapter_result,
            error)) {
        return nullptr;
    }

    std::vector<common_tool_definition> definitions;
    if (context.profile_snapshot) {
        if (context.profile_snapshot->id != context.profile_id) {
            error = "tool profile snapshot id does not match runtime profile";
            return nullptr;
        }
        definitions = context.profile_snapshot->tools;
    } else {
        definitions = catalog.load_profile(context.profile_id, error);
    }
    if (!error.empty()) {
        return nullptr;
    }

    std::vector<common_chat_tool> chat_tools;
    std::map<std::string, common_tool_definition> resolved_definitions;
    for (const auto & definition : definitions) {
        if (definition.name == "interaction.request" && !context.execution_control.interaction) continue;
        if (!definition.enabled || !is_definition_allowed(definition, registry, context)) {
            continue;
        }
        const auto review = common_agent_operation_review_policy(bindings.operation_reviews, definition.name);
        if (review == common_agent_operation_review_mode::deny) continue;
        const auto review_description = review == common_agent_operation_review_mode::ask
            ? " Host review policy: ask. Invoke this tool with the concrete operation to prepare its review. "
              "The host pauses for trusted approval before publishing the change or executing the command; "
              "ordinary answers and model reasoning cannot approve it."
            : "";
        std::string compact_error;
        const auto model_description = common_render_compact_tool_description(
            definition.name,
            definition.description + review_description,
            common_tool_model_input_schema(definition),
            common_tool_model_result_schema(definition),
            compact_error);
        if (!compact_error.empty()) {
            error = compact_error;
            return nullptr;
        }
        chat_tools.push_back({
            definition.name,
            model_description,
            common_tool_model_input_schema(definition),
            common_tool_model_result_schema(definition),
            definition.result_schema_json,
        });
        chat_tools.back().mcp_app_write_authorized = definition.mcp_app_write_authorized;
        if (definition.name == "dataset.schema" || definition.name == "dataset.sample" || definition.name == "dataset.inspect") {
            chat_tools.back().mcp_ui_metadata = R"({"resourceUri":"ui://llama-agent/apps/data-explorer","visibility":["model","app"]})";
        } else if (definition.name == "plan.get") {
            chat_tools.back().mcp_ui_metadata = R"({"resourceUri":"ui://llama-agent/apps/workflow-inspector","visibility":["model","app"]})";
#ifdef LLAMA_AGENT_INVESTIGATION_WORKSPACE_RESOURCE
        } else if (definition.name == "visualize.snapshot" || definition.name == "investigate.association.review") {
            chat_tools.back().mcp_ui_metadata = R"({"resourceUri":"ui://llama-agent/apps/investigation-workspace","visibility":["app"]})";
        } else if (definition.name.rfind("investigate.", 0) == 0 ||
                definition.name.rfind("visualize.", 0) == 0) {
            chat_tools.back().mcp_ui_metadata = R"({"resourceUri":"ui://llama-agent/apps/investigation-workspace","visibility":["model","app"]})";
#endif
#ifdef LLAMA_AGENT_DOCUMENT_EDITOR_RESOURCE
        } else if (definition.name == "document.create" || definition.name == "document.import" || definition.name == "document.open" || definition.name == "document.save" ||
                definition.name == "document.propose_patch" || definition.name == "document.apply_patch") {
            chat_tools.back().mcp_ui_metadata = R"({"resourceUri":"ui://llama-agent/apps/document-editor","visibility":["model","app"]})";
#endif
        }
        resolved_definitions.emplace(definition.name, definition);
        available_tools->insert(definition.name);
    }

    // The privileged adapter is unreachable through ordinary call()/async
    // execution. It is selected only after first-party app provenance checks.
    common_tool_registry user_review_registry;
    const auto review = resolved_definitions.find("investigate.association.review");
    if (review != resolved_definitions.end() && !context.scope.namespace_id.empty() && !context.scope.session_id.empty()) {
        auto user_bindings = bindings;
        user_bindings.investigation_reviewer_id = "authenticated-session:" + json::array({context.scope.namespace_id,context.scope.session_id}).dump();
        bool installed = false;
        if (!common_try_register_investigation_tool_adapter(review->second,user_bindings,user_review_registry,installed,error) || !installed)
            return nullptr;
    }
    error.clear();
    return std::make_unique<native_agent_tool_view>(
        context,
        std::move(registry),
        std::move(chat_tools),
        std::move(resolved_definitions),
        std::move(user_review_registry),
        std::move(bindings), std::make_shared<common_tool_catalog>(catalog));
}

mcp_agent_tool_provider::mcp_agent_tool_provider(
        std::string provider_id,
        agent_mcp_tool_client & client,
        std::string exposed_name_prefix,
        plan_validator validator,
        std::string learning_provider_kind,
        std::vector<std::string> read_only_tools)
    : provider_id(std::move(provider_id))
    , client(client)
    , exposed_name_prefix(std::move(exposed_name_prefix))
    , validator(std::move(validator))
    , learning_provider_kind(std::move(learning_provider_kind))
    , read_only_tools(std::move(read_only_tools)) {}

std::unique_ptr<agent_tool_view> mcp_agent_tool_provider::resolve_tools(
        const agent_tool_context & context,
        std::string & error) {
    std::vector<mcp_agent_tool_definition> listed_tools;
    if (!client.list_tools(context, listed_tools, error)) {
        return nullptr;
    }

    std::vector<common_chat_tool> chat_tools;
    std::vector<common_chat_tool> app_tools;
    std::map<std::string, mcp_agent_tool_definition> resolved_definitions;
    for (auto definition : listed_tools) {
        if (definition.provider_id.empty()) {
            definition.provider_id = provider_id;
        }
        const std::string exposed_name = make_mcp_exposed_name(
            exposed_name_prefix.empty() ? definition.provider_id : exposed_name_prefix,
            definition.name);
        const bool host_read_only = std::find(read_only_tools.begin(), read_only_tools.end(),
            definition.name) != read_only_tools.end();
        definition.app_read_only_authorized = host_read_only &&
            !definition.requires_confirmation && !definition.writes_memory && !definition.writes_plan;
        const bool model_visible = std::find(definition.ui_visibility.begin(),
            definition.ui_visibility.end(), "model") != definition.ui_visibility.end();
        const bool app_visible = std::find(definition.ui_visibility.begin(),
            definition.ui_visibility.end(), "app") != definition.ui_visibility.end();
        if (!model_visible && !app_visible) continue;
        const bool model_allowed = model_visible && is_mcp_definition_allowed(definition, exposed_name, context);
        const bool app_allowed = app_visible &&
            (context.allowed_exposed_tool_names.empty() ||
             std::find(context.allowed_exposed_tool_names.begin(), context.allowed_exposed_tool_names.end(), exposed_name) !=
                context.allowed_exposed_tool_names.end());
        if (!model_allowed && !app_allowed) continue;
        std::string compact_error;
        const auto & model_input_schema = definition.model_input_schema_json.empty()
            ? definition.input_schema_json
            : definition.model_input_schema_json;
        const auto & model_result_schema = definition.model_result_schema_json.empty()
            ? definition.result_schema_json
            : definition.model_result_schema_json;
        const auto model_description = common_render_compact_tool_description(
            exposed_name,
            definition.description,
            model_input_schema,
            model_result_schema,
            compact_error);
        if (!compact_error.empty()) {
            error = compact_error;
            return nullptr;
        }
        common_chat_tool descriptor{
            exposed_name,
            model_description,
            model_input_schema,
            model_result_schema,
            definition.result_schema_json,
        };
        descriptor.host_input_schema = definition.input_schema_json;
        descriptor.mcp_ui_metadata = definition.ui_metadata_json;
        descriptor.mcp_provider_id = definition.provider_id;
        descriptor.mcp_server_tool_name = definition.name;
        descriptor.collection_item_parameter = definition.collection_item_parameter;
        descriptor.collection_items_pointer = definition.collection_items_pointer;
        descriptor.item_lookup_parameter = definition.item_lookup_parameter;
        descriptor.mcp_app_read_only = definition.app_read_only_authorized;
        if (model_allowed) chat_tools.push_back(descriptor);
        if (app_allowed) app_tools.push_back(descriptor);
        if (!resolved_definitions.emplace(exposed_name, std::move(definition)).second) {
            error = "MCP provider exposes duplicate host tool name: " + exposed_name;
            return nullptr;
        }
    }

    error.clear();
    return std::make_unique<mcp_agent_tool_view>(
        context,
        client,
        std::move(chat_tools),
        std::move(app_tools),
        std::move(resolved_definitions),
        validator,
        learning_provider_kind);
}

void composite_agent_tool_provider::add_provider(agent_tool_provider & provider) {
    providers.push_back(&provider);
}

std::unique_ptr<agent_tool_view> composite_agent_tool_provider::resolve_tools(
        const agent_tool_context & context,
        std::string & error) {
    std::vector<std::unique_ptr<agent_tool_view>> resolved_views;
    std::vector<common_chat_tool> merged_chat_tools;
    std::vector<common_chat_tool> merged_app_tools;
    std::map<std::string, size_t> tool_owners;
    std::map<std::string, size_t> app_owners;

    for (auto * provider : providers) {
        if (provider == nullptr) {
            continue;
        }

        std::unique_ptr<agent_tool_view> view = provider->resolve_tools(context, error);
        if (!view) {
            return nullptr;
        }

        const size_t owner_index = resolved_views.size();
        for (const auto & tool : view->chat_tools()) {
            if (tool_owners.find(tool.name) != tool_owners.end()) {
                error = "duplicate tool exposed in composite provider: " + tool.name;
                return nullptr;
            }
            tool_owners.emplace(tool.name, owner_index);
            merged_chat_tools.push_back(tool);
            std::string app_provider_id;
            std::string app_server_tool_name;
            if (view->app_tool_provenance(tool.name, app_provider_id, app_server_tool_name)) {
                const auto app_owner = app_owners.find(tool.name);
                if (app_owner != app_owners.end() && app_owner->second != owner_index) {
                    error = "duplicate MCP App tool exposed in composite provider: " + tool.name;
                    return nullptr;
                }
                app_owners.emplace(tool.name, owner_index);
                if (std::none_of(merged_app_tools.begin(), merged_app_tools.end(), [&](const common_chat_tool & existing) {
                        return existing.name == tool.name;
                    })) {
                    merged_app_tools.push_back(tool);
                }
            }
        }
        for (const auto & tool : view->app_tools()) {
            const auto owner = app_owners.find(tool.name);
            if (owner != app_owners.end() && owner->second != owner_index) {
                error = "duplicate MCP App tool exposed in composite provider: " + tool.name;
                return nullptr;
            }
            app_owners.emplace(tool.name, owner_index);
            if (std::none_of(merged_app_tools.begin(), merged_app_tools.end(), [&](const common_chat_tool & existing) {
                    return existing.name == tool.name;
                })) {
                merged_app_tools.push_back(tool);
            }
        }
        resolved_views.push_back(std::move(view));
    }

    error.clear();
    return std::make_unique<composite_agent_tool_view>(
        std::move(resolved_views),
        std::move(merged_chat_tools),
        std::move(merged_app_tools),
        std::move(tool_owners),
        std::move(app_owners));
}

bool agent_dispatch_chat_tool_calls(
        common_chat_msg & assistant_message,
        agent_tool_view & tool_view,
        size_t max_calls,
        common_tool_chat_dispatch_result & result,
        std::string & error,
        const std::function<void(const agent_tool_call &, const agent_tool_result &)> & observer) {
    result = {};
    if (assistant_message.role != "assistant") {
        error = "only assistant messages may contain tool calls";
        return false;
    }
    if (assistant_message.tool_calls.size() > max_calls) {
        error = "tool call batch exceeds configured limit";
        return false;
    }

    for (size_t index = 0; index < assistant_message.tool_calls.size(); ++index) {
        auto & call = assistant_message.tool_calls[index];
        if (call.id.empty()) {
            call.id = "tool-call-" + std::to_string(index + 1);
        }

        const agent_tool_call requested_call{call.id, call.name, call.arguments};
        if (!tool_view.exposes_tool(call.name)) {
            error = "tool is not exposed by the authorized runtime view: " + call.name;
            return false;
        }
        if (!tool_view.validate(requested_call, error)) {
            if (error.empty()) error = "tool call failed runtime authorization or validation";
            return false;
        }

        const auto tool_result = tool_view.call(requested_call, error);
        if (observer) { try { observer(requested_call, tool_result); } catch (...) {} }
        common_chat_msg tool_message;
        tool_message.role = "tool";
        tool_message.tool_name = call.name;
        tool_message.tool_call_id = call.id;
        tool_message.content = tool_result.content_json;
        if (tool_result.ok) {
            ++result.executed;
        }
        result.tool_messages.push_back(std::move(tool_message));
    }

    error.clear();
    return true;
}
