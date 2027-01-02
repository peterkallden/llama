#include "tools/agent/runtime/agent-runtime-execution.h"
#include "tools/agent/tooling/agent-tool-provider.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "agent/agent-bootstrap.h"
#include "agent/method-phases.h"
#include "plan/plan-context.h"
#include "agent/agent-package-json.h"
#include "agent/template-library.h"
#include "memory/memory-in-memory.h"
#include "plan/plan-in-memory.h"
#include "plan/plan-scheduler.h"
#include "plan/plan-policy.h"
#include "test-plan-route-entry.h"
#ifdef LLAMA_RECOVERY_TEST_SQLITE
#include "plan/sqlite/plan-sqlite.h"
#endif

#include <algorithm>
#include <filesystem>
#include <functional>
#include <stdexcept>

namespace {
using json = nlohmann::ordered_json;
void check(bool condition, const std::string & reason) {
    if (!condition) throw std::runtime_error(reason);
}

// These are ordinary configured workflows. No provider-name routing or live
// network/model is involved in exercising the production runtime driver.
const char * package_json = R"({
 "schema_version":2,"name":"recovery-contract","version":"v1",
 "workflows":[
  {"id":"discover","workflow_ref":"workflow://catalog/discover","workflow_revision":"v1",
   "graph_revision":"discover-v1","family":"openapi","allowed_tools":["catalog.list"],
   "start_state":"start","terminal_states":["listed"],
   "transitions":[{"id":"search","from":"start","to":"listed","tool":"catalog.list","arguments":"{\"query\":\"green space\"}"}],
   "continuation_links":[{"from_transition":"search","from_terminal_state":"listed",
    "workflow_ref":"workflow://catalog/evidence","workflow_revision":"v1",
    "bindings":[{"transition":"get","tool":"catalog.get","target":"/id","source":"/result/host_item_candidates","candidate_id":"/id"}]}]},
  {"id":"evidence","workflow_ref":"workflow://catalog/evidence","workflow_revision":"v1",
   "graph_revision":"evidence-v1","family":"openapi","resource_read_policy":"chunked",
   "allowed_tools":["catalog.get","web.fetch","resource.inspect","resource.read"],
   "start_state":"start","terminal_states":["unavailable","read"],
   "transitions":[
    {"id":"get","from":"start","to":"record","tool":"catalog.get","arguments":"{}"},
    {"id":"depth","from":"record","to":"fetchable","kind":"model_choice","choices":[
     {"id":"fetch","description":"Inspect required full text","to":"fetchable","requires":["/result/full_text_url"]},
     {"id":"try_another","description":"Full text is required but no usable location exists; retain shallow evidence and request another candidate","to":"unavailable"}]},
    {"id":"fetch","from":"fetchable","to":"fetched","tool":"web.fetch","arguments":"{}",
     "failure_terminal_state":"unavailable","handled_http_statuses":[403,404],
     "bindings":[{"target":"/url","from":"get","source":"/result/full_text_url"}]},
    {"id":"inspect","from":"fetched","to":"inspected","tool":"resource.inspect","arguments":"{}",
     "bindings":[{"target":"/uri","from":"fetch","source":"/resources/0/uri"}]},
    {"id":"read","from":"inspected","to":"read","tool":"resource.read","arguments":"{\"representation\":\"text\",\"max_bytes\":512}",
     "bindings":[{"target":"/uri","from":"fetch","source":"/resources/0/uri"}]}],
   "continuation_links":[{"from_terminal_state":"unavailable","max_uses":1,
    "workflow_ref":"workflow://catalog/evidence","workflow_revision":"v1",
    "bindings":[{"transition":"get","tool":"catalog.get","target":"/id","source":"/handoff/value/result/host_item_candidates","candidate_id":"/id"}]}]}
 ],
 "blueprints":[
  {"id":"discover","goal":"Discover candidate works","success_criteria":"Returned identities are preserved",
   "workflow_policy":"required","workflow_bindings":[{"workflow_ref":"workflow://catalog/discover","workflow_revision":"v1"}],
   "steps":[{"id":"discover","title":"Discover","objective":"Find candidate works"}]},
  {"id":"evidence","goal":"Inspect a selected work","success_criteria":"Inspect text or disclose the access limitation",
   "workflow_policy":"required","workflow_bindings":[{"workflow_ref":"workflow://catalog/evidence","workflow_revision":"v1"}],
   "steps":[{"id":"inspect","title":"Inspect","objective":"Inspect the selected evidence"}]}
 ]})";

const char * call_package_json = R"({
 "schema_version":2,"name":"workflow-call-contract","version":"v1",
 "workflows":[
  {"id":"caller","workflow_ref":"workflow://test/caller","workflow_revision":"v1",
   "graph_revision":"caller-v1","family":"openapi","allowed_tools":["catalog.list"],
   "start_state":"start","terminal_states":["listed"],
   "transitions":[{"id":"list-items","from":"start","to":"listed","tool":"catalog.list","arguments":"{\"query\":\"green space\"}"}],
   "continuation_links":[{"from_transition":"list-items","from_terminal_state":"listed",
    "workflow_ref":"workflow://test/child","workflow_revision":"v1","returns_to_caller":true,"max_uses":1,
    "bindings":[{"transition":"list-items","tool":"catalog.get","target":"/id",
      "source":"/result/host_item_candidates","candidate_id":"/id"}]}]},
  {"id":"child","workflow_ref":"workflow://test/child","workflow_revision":"v1",
   "graph_revision":"child-v1","family":"openapi","allowed_tools":["catalog.get"],
   "start_state":"start","terminal_states":["done"],
   "transitions":[{"id":"list-items","from":"start","to":"done","tool":"catalog.get","arguments":"{}"}]}
 ],
 "blueprints":[
  {"id":"caller","goal":"List and inspect a work","success_criteria":"The inspected result is retained",
   "workflow_policy":"required","workflow_bindings":[{"workflow_ref":"workflow://test/caller","workflow_revision":"v1"}],
   "steps":[{"id":"list","title":"List","objective":"Discover works"}]},
  {"id":"child","goal":"Inspect the selected work","success_criteria":"Result is retained",
   "workflow_policy":"required","workflow_bindings":[{"workflow_ref":"workflow://test/child","workflow_revision":"v1"}],
   "steps":[{"id":"get","title":"Get","objective":"Inspect work"}]}
 ]})";

class source_view final : public agent_tool_view {
public:
    std::vector<common_chat_tool> tools = {
        {"catalog.list", "Find candidate works", R"({"type":"object","required":["query"],"properties":{"query":{"type":"string"}},"additionalProperties":false})"},
        {"catalog.get", "Read one returned work", R"({"type":"object","required":["id"],"properties":{"id":{"type":"string"},"language":{"type":"string"}},"additionalProperties":false})"},
        {"web.fetch", "Fetch the returned full text", R"({"type":"object","required":["url"],"properties":{"url":{"type":"string"}},"additionalProperties":false})"},
        {"resource.inspect", "Inspect a resource", R"({"type":"object","required":["uri"],"properties":{"uri":{"type":"string"}},"additionalProperties":false})"},
        {"resource.read", "Read resource text", R"({"type":"object","required":["uri"],"properties":{"uri":{"type":"string"},"representation":{"type":"string"},"max_bytes":{"type":"integer"},"offset":{"type":"integer"}},"additionalProperties":false})"},
    };
    std::vector<std::string> lookups, fetched;
    size_t searches = 0, inspections = 0, reads = 0;
    bool second_blocked = false, singleton = false;
    bool call_case = false;
    size_t missing_urls = 0;
    common_runtime_resource_ref full_text;
    std::string text;

    const std::vector<common_chat_tool> & chat_tools() const override { return tools; }
    bool exposes_tool(const std::string & name) const override {
        return std::any_of(tools.begin(), tools.end(), [&](const auto & tool) { return tool.name == name; });
    }
    bool is_read_only(const std::string &) const override { return true; }
    bool is_policy_gated(const std::string &) const override { return false; }
    bool validate(const agent_tool_call & call, std::string & error) const override {
        error.clear(); return exposes_tool(call.name) && json::parse(call.arguments_json, nullptr, false).is_object();
    }
    agent_tool_result call(const agent_tool_call & call, std::string & error) override {
        check(validate(call, error), "runtime dispatched an unauthorized or invalid call");
        const auto args = json::parse(call.arguments_json);
        agent_tool_result result;
        result.ok = true; result.tool_call_id = call.id; result.tool_name = call.name;
        if (call.name == "catalog.list") {
            ++searches;
            auto candidates = json::array({{{"id","W1"},{"title","First work"}}});
            if (!singleton) { candidates.push_back({{"id","W2"},{"title","Second work"}}); candidates.push_back({{"id","W3"},{"title","Third work"}}); }
            result.content_json = json{{"host_item_parameter","id"},{"host_item_candidates",candidates}}.dump();
        } else if (call.name == "catalog.get") {
            check(args.value("language", std::string{}) == "en", "route change discarded an execution host constraint");
            const auto id = args.at("id").get<std::string>();
            check(id == "W1" || id == "W2", "lookup did not use an untried observed identity");
            check(std::find(lookups.begin(), lookups.end(), id) == lookups.end(), "candidate was looked up twice");
            lookups.push_back(id);
            result.content_json = json{{"id",id},{"abstract_text","Only the abstract is currently available."},
                {"full_text_url","https://example.org/"+id+".txt"}}.dump();
            if (lookups.size() <= missing_urls) {
                auto record = json::parse(result.content_json);
                record.erase("full_text_url");
                result.content_json = record.dump();
            }
        } else if (call.name == "web.fetch") {
            const auto url = args.at("url").get<std::string>();
            fetched.push_back(url);
            const bool first = url == "https://example.org/W1.txt";
            if (first || second_blocked) {
                result.ok = false; result.failure_code = "tool.web_fetch.request_failed";
                result.failure_class = common_tool_failure_class::network;
                result.http.status = first ? 403 : 404;
                result.safe_summary = "Full text is unavailable";
                result.raw_diagnostic = "HTTP status " + std::to_string(result.http.status);
            } else {
                check(url == "https://example.org/W2.txt", "fetch used an invented URL");
                result.resource_refs = {full_text};
                result.content_json = json{{"resource_ref",full_text.uri},{"status",200}}.dump();
            }
        } else if (call.name == "resource.inspect") {
            ++inspections; check(args.at("uri") == full_text.uri, "inspected a different resource");
            result.content_json = json{{"uri",full_text.uri},{"size_bytes",text.size()}}.dump();
            result.resource_refs = {full_text};
        } else if (call.name == "resource.read") {
            ++reads; check(args.at("uri") == full_text.uri, "read a different resource");
            const size_t offset = args.value("offset", size_t{0});
            const size_t limit = args.value("max_bytes", size_t{512});
            result.content_json = json{{"uri",full_text.uri},{"text",text.substr(offset,limit)},
                {"offset",offset},{"has_more",offset+limit<text.size()}}.dump();
            result.resource_refs = {full_text};
        }
        if (result.ok) {
            json envelope{{"ok",true},{"result",json::parse(result.content_json)}};
            if (!result.resource_refs.empty()) {
                envelope["resources"] = json::array();
                for (const auto & resource : result.resource_refs)
                    envelope["resources"].push_back({{"uri",resource.uri}});
            }
            result.content_json = envelope.dump();
        }
        error.clear(); return result;
    }
    bool supports_async_call(const std::string &) const override { return false; }
    bool begin_call_async(const agent_tool_call &, agent_tool_pending_call &, std::string &) override { return false; }
    bool poll_call_async(const agent_tool_pending_call &, bool &, agent_tool_result &, std::string &) override { return false; }
    bool cancel_call_async(const agent_tool_pending_call &, std::string &) override { return false; }
};

class model final : public common_agent_inference {
public:
    explicit model(source_view & view) : view(view) {}
    source_view & view;
    size_t selections = 0, extraction_calls = 0, draft_calls = 0, review_calls = 0;
    bool generate(const common_agent_generation_request & request, common_agent_generation_result & result) override {
        result = {}; result.status = common_agent_generation_status::completed;
        result.stop_reason = common_agent_generation_stop_reason::eos; result.decoded_tokens = 1;
        if (request.purpose == common_agent_generation_purpose::operation_selection) {
            const auto schema = json::parse(request.json_schema);
            check(schema.contains("properties") && schema["properties"].contains("id"), "unexpected semantic operation or argument generation: " + schema.dump());
            const auto ids = schema["properties"]["id"]["enum"].get<std::vector<std::string>>();
            check(!ids.empty(), "no observed candidates");
            if (std::find(ids.begin(), ids.end(), "try_another") != ids.end()) {
                result.content = json{{"id",std::find(ids.begin(),ids.end(),"fetch") != ids.end() ? "fetch" : "try_another"}}.dump();
                return true;
            }
            for (const auto & prior : view.lookups)
                check(std::find(ids.begin(), ids.end(), prior) == ids.end(), "used candidate reached the model again");
            ++selections; result.content = json{{"id",ids.front()}}.dump();
        } else if (request.purpose == common_agent_generation_purpose::resource_chunk_extraction) {
            check(request.resource_chunk && !request.resource_chunk->segments.empty(), "extraction lacks a host slice");
            ++extraction_calls;
            const auto & paragraph = request.resource_chunk->segments.front().text;
            const auto end = paragraph.find('.');
            result.content = end == std::string::npos ? "status: no_findings" :
                "status: findings\nevidence: " + paragraph.substr(0,end+1);
        } else if (request.purpose == common_agent_generation_purpose::reflection) {
            ++review_calls;
            check(view.lookups.size() == (view.singleton || view.call_case ? 1u : 2u), "reflection ran before the required fallback");
            std::string context;
            for(const auto & message:request.messages) context+=message.content;
            const auto contract=context.find("[Host execution and answer contract]");
            check(context.find("\"mandatory_remaining\":false")!=std::string::npos,
                "review did not receive host continuation closure (blocked="+std::to_string(view.second_blocked)+
                ", singleton="+std::to_string(view.singleton)+", missing="+std::to_string(view.missing_urls)+
                "): "+(contract==std::string::npos ? std::string("contract absent") : context.substr(contract,1600)));
            if((view.second_blocked || view.singleton) && !view.call_case)
                check(context.find("\"partial_allowed\":true")!=std::string::npos,
                    "bounded source failure was not presented as an allowed qualified partial answer");
            result.content = R"({"decision":"accept","assurance_action":"accept","ready_to_answer":true})";
        } else if (request.purpose == common_agent_generation_purpose::draft) {
            ++draft_calls;
            check(view.lookups.size() == (view.singleton || view.call_case ? 1u : 2u), "draft bypassed required candidate recovery");
            if (!view.second_blocked && !view.singleton && !view.call_case) {
                check(view.inspections && view.reads && extraction_calls > 1,
                    "draft preceded chunked full-text analysis (inspections=" + std::to_string(view.inspections) +
                    ", reads=" + std::to_string(view.reads) + ", extractions=" + std::to_string(extraction_calls) +
                    ", source_bytes=" + std::to_string(view.full_text.size_bytes) + ")");
            }
            result.content = view.call_case ? "The selected work was inspected." :
                view.second_blocked || view.singleton ? "Abstract evidence retained; full-text attempts were blocked." :
                "The second work was read and analyzed from the retrieved full text.";
        } else throw std::runtime_error("unexpected inference purpose in workflow recovery contract");
        return true;
    }
};

class observing_store final : public common_plan_store {
public:
    explicit observing_store(common_plan_store & backend) : backend(backend) {}
    common_plan_store & backend;
    std::function<void(const common_plan_operation &)> after_commit;
    bool open(const std::string & path, std::string & error) override { return backend.open(path,error); }
    void close() override { backend.close(); }
    bool create(const common_plan_state & plan, std::string & error) override { return backend.create(plan,error); }
    std::optional<common_plan_state> get(const std::string & id, std::string & error) override { return backend.get(id,error); }
    std::vector<common_plan_state> list(std::string & error) override { return backend.list(error); }
    std::vector<common_plan_event> history(const std::string & id, std::string & error) override { return backend.history(id,error); }
    bool erase(const std::string & id, std::string & error) override { return backend.erase(id,error); }
    bool apply(const common_plan_operation & op, common_plan_state & plan, std::string & error) override {
        if (!backend.apply(op,plan,error)) return false;
        if (after_commit) after_commit(op);
        return true;
    }
};

void run_recovery(common_plan_store & backend, const std::string & path, bool blocked, bool singleton, bool restart,
        size_t missing_urls = 0) {
    observing_store plans(backend);
    common_memory_in_memory_store memories;
    std::string error;
    check(memories.open("",error) && plans.open(path,error), error);
    common_agent_bootstrap_package package;
    check(common_agent_package_parse_json(package_json,package,error), error);
    common_agent_bootstrap_config bootstrap;
    bootstrap.namespace_id = "local"; bootstrap.session_id = "default"; bootstrap.install_procedures = false;
    common_agent_bootstrap_result installed;
    check(common_agent_install_bootstrap_package(memories,plans,bootstrap,package,{},installed,error), error);
    std::vector<common_blueprint_candidate> blueprints;
    for (const auto & id : installed.installed_blueprint_ids) {
        const auto definition = plans.get(id,error); check(definition.has_value(), error);
        blueprints.push_back(common_agent_template_candidate(id.substr(id.rfind(':')+1),*definition));
    }
    auto blobs = std::make_shared<agent_in_memory_blob_store>();
    agent_catalogued_resource_store resources(blobs,std::make_unique<agent_in_memory_resource_catalog>());
    agent_resource_put_request put;
    put.name = "paper.txt"; put.scope = common_runtime_resource_scope::session;
    put.session_id = "default"; put.turn_id = "recovery";
    for (size_t i=0; i<12; ++i)
        put.text += "The study compared tree cover and health outcomes in cohort " + std::to_string(i) +
            ". The analysis reported a sustained association while acknowledging observational limitations.\n\n";
    agent_resource_descriptor resource;
    check(resources.put_text(put,resource,error),error);
    source_view view;
    view.second_blocked = blocked; view.singleton = singleton; view.text = put.text;
    view.missing_urls = missing_urls;
    view.full_text.uri = resource.uri; view.full_text.name = resource.name;
    view.full_text.mime_type = "text/plain"; view.full_text.size_bytes = resource.size_bytes;
    model inference(view);
    common_agent_runtime_tooling tooling;
    tooling.tools = view.tools; tooling.tool_view = &view; tooling.profile_tools_active = true;
    tooling.resource_runtime.store = &resources; tooling.resource_runtime.turn_id = "recovery";
    common_agent_scope scope;
    scope.namespace_id = "local"; scope.session_id = "default"; scope.turn_id = "recovery";
    scope.plan_scope = common_plan_scope::turn;
    std::string plan_id;
    std::vector<common_memory_hit> hits;
    common_agent_runtime_policy policy;
    policy.max_iterations = 16; policy.max_tool_rounds = 16;
    policy.enable_reflection = true; policy.max_reflection_rounds = 2;
    common_agent_runtime_config config;
    config.max_continuations = singleton ? 1 : 2;
    config.generation_config.n_predict = 256;
    config.generation_config.generation_trace = true;
    config.generation_config.context_budgets.resource_chunk_max_bytes = 512;
    config.generation_config.context_budgets.resource_chunk_overlap_bytes = 0;
    config.context_budgets = config.generation_config.context_budgets;
    common_agent_orchestration_config orchestration;
    orchestration.agent_plan = "off"; orchestration.agent_blueprint = "discover";
    orchestration.prompt = "Find candidate works, inspect the full text, and try another work if access fails.";
    const auto make_execution = [&]() {
        common_agent_runtime_driver_execution execution{memories,plans,inference,policy,config,orchestration,
            plan_id,scope,blueprints,std::nullopt,hits,common_memory_scope::session,false,tooling};
        execution.tool_output_format = common_agent_tool_output_format::native;
        execution.tool_argument_bindings.push_back({"catalog.get", R"({"language":"en"})", "host-configuration", false});
        return execution;
    };
    auto execution = make_execution();
    auto cancellation = std::make_shared<common_agent_runtime_cancellation_state>();
    if (restart) {
        execution.execution_control.cancellation = cancellation;
        plans.after_commit = [&](const common_plan_operation & op) {
            if (op.workflow_continuation_record && op.workflow_continuation_record->source_terminal_state == "unavailable")
                cancellation->request_cancel("stop after atomic fallback checkpoint");
        };
    }
    common_agent_result result;
    const bool first_ok = run_agent_runtime_driver(execution,result,error);
    if (restart) {
        check(!first_ok && cancellation->is_cancelled() && view.lookups == std::vector<std::string>{"W1"},
            "interruption did not occur between committed W2 work and its execution: " + error);
        plans.after_commit = {};
        plans.close(); check(plans.open(path,error),error);
        auto resumed = make_execution();
        check(run_agent_runtime_driver(resumed,result,error),error);
    } else check(first_ok,error);
    check(result.error.empty() && !result.response.empty(), "recovery failed to reach a bounded final answer: " + result.error);
    check(view.searches == 1 && view.lookups == (singleton ? std::vector<std::string>{"W1"} : std::vector<std::string>{"W1","W2"}),
        "recovery repeated discovery or failed to inspect a distinct candidate");
    check(view.fetched.size() == view.lookups.size() - std::min(missing_urls,view.lookups.size()),
        "fetch count does not match the host-observed full-text locations");
    check(inference.selections == view.lookups.size(), "resume repeated model candidate selection");
    check(inference.draft_calls && inference.review_calls, "recovery did not reach answer review");
    const auto saved = plans.get(plan_id,error); check(saved.has_value(),error);
    check(saved->workflow_continuation_history.size() == (singleton ? 1u : 2u), "no-op handoff consumed a transition");
    if (missing_urls) {
        size_t unavailable_choices = 0;
        for (const auto & observation : saved->observations) {
            if (observation.source != "workflow_terminal_choice") continue;
            const auto outcome = json::parse(observation.summary);
            if (outcome.value("choice_id",std::string{}) != "try_another") continue;
            ++unavailable_choices;
            check(outcome.value("terminal_state",std::string{}) == "unavailable" &&
                outcome.contains("handoff") && !outcome.contains("failure") &&
                !outcome.contains("http_status"), "missing URL became a fabricated HTTP failure or lost its frontier");
        }
        check(unavailable_choices == std::min(missing_urls,view.lookups.size()), "missing locator outcomes were lost");
    }
    if (!blocked && !singleton) {
        size_t chunks = 0;
        for (const auto & observation : saved->observations) if (observation.source == "resource_chunk") ++chunks;
        check(chunks > 1, "successful fallback did not persist chunk analysis");
    }
    plans.close();
}

class method_call_model final : public common_agent_inference {
public:
    source_view & view;
    model fallback;
    bool method;
    bool nested;
    method_call_model(source_view & source, bool enabled, bool nested_call = false)
        : view(source), fallback(source), method(enabled), nested(nested_call) {}
    bool generate(const common_agent_generation_request & request, common_agent_generation_result & result) override {
        if (!method) return fallback.generate(request,result);
        result={};result.status=common_agent_generation_status::completed;
        result.stop_reason=common_agent_generation_stop_reason::eos;result.decoded_tokens=1;
        if (request.purpose==common_agent_generation_purpose::operation_selection && view.searches>0) {
            const auto schema=json::parse(request.json_schema);
            if (schema.contains("oneOf")) {
                const auto tool=schema["oneOf"][0]["properties"]["tool"]["enum"][0].get<std::string>();
                result.content=json{{"tool",tool},{"args",tool=="catalog.get" ? json{{"id","W1"}} : json{{"query","green space"}}}}.dump();
                return true;
            }
            if (schema.value("type",std::string{})=="string" && schema.contains("enum")) {
                result.content=schema["enum"][0].dump();return true;
            }
            if (schema.contains("properties") && schema["properties"].contains("query")) {
                result.content=R"({"query":"green space"})";return true;
            }
            if (schema.contains("properties") && schema["properties"].contains("id") &&
                    !schema["properties"]["id"].contains("enum")) {
                result.content=R"({"id":"W1"})";return true;
            }
            return fallback.generate(request,result);
        }
        if (request.purpose==common_agent_generation_purpose::planner) {
            check(std::none_of(request.messages.begin(),request.messages.end(),[](const auto & message){
                return message.content.find("Registered workflow choices")!=std::string::npos;
            }),"workflow call catalog leaked into the operation planner");
            result.content=R"({"method_phase":"p1","goal":"Inspect selected work","steps":[{"tool":"catalog.list","args":{"query":"green space"}}]})";
        } else if (request.purpose==common_agent_generation_purpose::tool_family_selection) {
            result.content="TOOLS: catalog";
        } else if (request.purpose==common_agent_generation_purpose::draft) {
            result.content="The selected work was inspected.";
        } else if (request.purpose==common_agent_generation_purpose::reflection) {
            const bool child_scope=std::any_of(request.messages.begin(),request.messages.end(),[](const auto & message){
                return message.content.find("Current assignment: called workflow")!=std::string::npos;
            });
            if (child_scope && !view.lookups.empty()) {
                check(std::any_of(request.messages.begin(), request.messages.end(), [](const auto & message) {
                    return message.content.find("Success criteria: ") != std::string::npos &&
                        message.content.find("Caller input; context for this investigation") != std::string::npos;
                }), "called workflow did not receive its own completion criteria and separate caller input");
                result.content=R"({"decision":"accept","assurance_action":"accept","task_outcome":"satisfied","ready_to_answer":true})";
                return true;
            }
            check(std::any_of(request.messages.begin(),request.messages.end(),[](const auto & message){
                return message.content.find("Registered workflow choices")!=std::string::npos &&
                    message.content.find("workflow://test/child")!=std::string::npos;
            }),"parent method review lacks its registered workflow call catalog");
            result.content=view.lookups.empty()
                ? R"({"decision":"revise","assurance_action":"revise_plan","task_outcome":"remaining","revision_guidance":["Inspect the selected work"],"issues":[],"phase_reviews":[{"phase_id":"p1","status":"remaining","reason":"Discovery is complete; inspect the work","evidence_ids":[],"next_work_kind":"workflow","next_work_goal":"workflow://test/child"}]})"
                : R"({"decision":"accept","assurance_action":"accept","task_outcome":"satisfied","ready_to_answer":true,"phase_reviews":[{"phase_id":"p1","status":"satisfied","reason":"Child returned the inspected work","evidence_ids":[]},{"phase_id":"p2","status":"satisfied","reason":"Parent reviewed the complete returned result","evidence_ids":[]}]})";
        } else return fallback.generate(request,result);
        if (nested && request.purpose==common_agent_generation_purpose::reflection && view.lookups.empty()) {
            auto review=json::parse(result.content);
            review["phase_reviews"][0]["next_work_goal"]="workflow://test/caller";
            result.content=review.dump();
        }
        return true;
    }
};

void run_workflow_call_return(bool restart, bool method = false, bool nested = false, bool legacy = false) {
    common_plan_in_memory_store backend;
    observing_store plans(backend);
    common_memory_in_memory_store memories;
    std::string error;
    check(memories.open("", error) && plans.open("", error), error);
    common_agent_bootstrap_package package;
    check(common_agent_package_parse_json(call_package_json, package, error), error);
    if (method) {
        auto parent=package.blueprints.front();
        parent.id="method";
        parent.phase_review_required=true;
        parent.workflow_policy=common_plan_workflow_policy::preferred;
        parent.workflow_bindings.clear();
        common_plan_step review;
        review.id="review";review.title="Review result";review.objective="Assess the complete result after the child returns";
        review.depends_on={parent.steps.front().id};
        parent.steps.push_back(std::move(review));
        package.blueprints.push_back(std::move(parent));
        auto & child=package.workflows.back().definition;
        child.transitions.front().model_supplies_arguments=true;
        if (legacy) {child.transitions.clear();child.start_state.clear();child.terminal_states.clear();}
    }

    common_agent_bootstrap_config bootstrap;
    bootstrap.namespace_id = "local";
    bootstrap.session_id = "default";
    bootstrap.install_procedures = false;
    common_agent_bootstrap_result installed;
    check(common_agent_install_bootstrap_package(memories, plans, bootstrap, package, {}, installed, error), error);
    std::vector<common_blueprint_candidate> blueprints;
    for (const auto & id : installed.installed_blueprint_ids) {
        const auto definition = plans.get(id, error);
        check(definition.has_value(), error);
        blueprints.push_back(common_agent_template_candidate(id.substr(id.rfind(':') + 1), *definition));
    }
    source_view view;
    view.call_case = true;
    view.singleton = true;
    method_call_model inference(view,method,nested);
    common_agent_runtime_tooling tooling;
    tooling.tools = view.tools;
    tooling.tool_view = &view;
    tooling.profile_tools_active = true;
    common_agent_scope scope;
    scope.namespace_id = "local";
    scope.session_id = "default";
    scope.turn_id = "call-return";
    scope.plan_scope = common_plan_scope::turn;
    std::string plan_id;
    std::vector<common_memory_hit> hits;
    common_agent_runtime_policy policy;
    policy.max_iterations = 16;
    policy.max_tool_rounds = 16;
    policy.enable_reflection = true;
    policy.max_reflection_rounds = 2;
    common_agent_runtime_config config;
    config.max_continuations = 4;
    config.generation_config.n_predict = 256;
    common_agent_orchestration_config orchestration;
    orchestration.agent_plan = "off";
    orchestration.agent_blueprint = method ? "method" : "caller";
    orchestration.prompt = "List and inspect the selected work.";
    const auto make_execution = [&]() {
        common_agent_runtime_driver_execution execution{memories, plans, inference, policy, config, orchestration,
            plan_id, scope, blueprints, std::nullopt, hits, common_memory_scope::session, false, tooling};
        execution.tool_output_format = common_agent_tool_output_format::native;
        execution.tool_argument_bindings.push_back({"catalog.get", R"({"language":"en"})", "host-configuration", false});
        return execution;
    };
    auto execution = make_execution();
    auto cancellation = std::make_shared<common_agent_runtime_cancellation_state>();
    if (restart) {
        execution.execution_control.cancellation = cancellation;
        plans.after_commit = [&](const common_plan_operation & operation) {
            bool checkpoint=operation.workflow_call_frame.has_value() && !legacy;
            if (legacy && operation.observation && operation.observation->source=="response_review") {
                const auto review=json::parse(operation.observation->summary);
                checkpoint=review.value("accepted",false) && review.contains("child_result");
            }
            if (checkpoint) cancellation->request_cancel("stop at durable child call checkpoint");
        };
    }
    common_agent_result result;
    const bool first_ok = run_agent_runtime_driver(execution, result, error);
    if (restart) {
        check(!first_ok && cancellation->is_cancelled() && view.searches == 1 &&
            (legacy ? view.lookups==std::vector<std::string>{"W1"} : view.lookups.empty()),
            "call checkpoint did not stop before child execution: " + error);
        plans.after_commit = {};
        auto resumed = make_execution();
        check(run_agent_runtime_driver(resumed, result, error), error);
    } else check(first_ok, error);
    check(result.response == "The selected work was inspected." && view.searches == (nested ? 2u : 1u) &&
        view.lookups == std::vector<std::string>{"W1"}, "workflow call did not return to caller synthesis");
    const auto saved = plans.get(plan_id, error);
    check(saved && saved->workflow_call_stack.empty() && saved->workflow_continuation_history.size() == (nested ? 2u : 1u) &&
        saved->route_binding && saved->route_binding->workflow_ref == (method ? "" : "workflow://test/caller"),
        "called workflow did not restore its original route exactly once");
    if (method) {
        check(!common_agent_method_has_remaining(*saved),"parent phases did not close after reviewing the returned evidence");
        check(saved->goal==orchestration.prompt && saved->purpose==orchestration.prompt,
            "caller task objective was replaced by a slice goal or augmented method prompt");
    }
    if (legacy) check(common_plan_render_reasoning_observations(*saved).find("The selected work was inspected.")!=std::string::npos,
        "reviewed advisory child result was not retained as model-authored work for its caller");
    plans.close();
}
} // namespace


class rollover_inference final : public common_agent_inference {
public:
    size_t plans=0, reviews=0, drafts=0;
    bool reject_partial=false, limit_partial=false;
    bool generate(const common_agent_generation_request & request, common_agent_generation_result & result) override {
        result.status=common_agent_generation_status::completed;
        result.stop_reason=common_agent_generation_stop_reason::eos;
        bool closing=false;
        for (const auto & message:request.messages)
            closing=closing || message.content.find("execution_budget_exhausted")!=std::string::npos;
        if (closing && request.purpose==common_agent_generation_purpose::reflection) {
            ++reviews;
            result.content=reject_partial
                ? R"({"decision":"abort","assurance_action":"fail_bounded","task_outcome":"blocked","revision_guidance":["Unsupported claims remain"]})"
                : R"({"decision":"accept","assurance_action":"accept","task_outcome":"blocked","ready_to_answer":true,"resolved_issue_ids":["review-1-1"],"phase_reviews":[{"phase_id":"p1","status":"satisfied","reason":"First source inspected","evidence_ids":["e2"]},{"phase_id":"p2","status":"remaining","reason":"Budget prevents inspection","evidence_ids":[]}]})";
            return true;
        }
        if (closing && request.purpose==common_agent_generation_purpose::draft) {
            ++drafts;result.content="First source inspected. Budget exhausted; second source remains uninspected.";
            if (limit_partial) result.stop_reason=common_agent_generation_stop_reason::limit;
            return true;
        }
        if (request.purpose==common_agent_generation_purpose::planner) {
            ++plans;
            result.content= plans==1
                ? R"({"method_phase":"p1","goal":"Inspect both sources","steps":[{"tool":"catalog.list","args":{"query":"first"},"mode":"tool"}]})"
                : R"({"method_phase":"p1","goal":"Inspect remaining source","steps":[{"tool":"catalog.list","args":{"query":"second"},"mode":"tool"}]})";
        } else if (request.purpose==common_agent_generation_purpose::reflection) {
            ++reviews;
            result.content=reviews==1
                ? R"({"decision":"revise","assurance_action":"revise_plan","task_outcome":"remaining","revision_guidance":["Inspect remaining source"],"phase_reviews":[{"phase_id":"p1","status":"satisfied","reason":"First source inspected","evidence_ids":["e2"]},{"phase_id":"p2","status":"remaining","reason":"Second source pending","evidence_ids":[]}]})"
                : R"({"decision":"accept","assurance_action":"accept","task_outcome":"satisfied","ready_to_answer":true,"phase_reviews":[{"phase_id":"p1","status":"satisfied","reason":"First source retained","evidence_ids":[]},{"phase_id":"p2","status":"satisfied","reason":"Second source inspected","evidence_ids":[]}]})";
        } else if (request.purpose==common_agent_generation_purpose::draft) {
            ++drafts; result.content="Both sources inspected.";
        } else if (request.purpose==common_agent_generation_purpose::tool_family_selection) result.content="TOOLS: catalog";
        else throw std::runtime_error("unexpected rollover generation purpose");
        return true;
    }
};

void run_capacity_rollover(size_t tool_budget = 4, bool reject_partial = false, bool limit_partial = false) {
    common_plan_policy_config limits; limits.max_steps=2;
    common_plan_in_memory_store plans{common_plan_policy(limits)};
    common_memory_in_memory_store memories;
    std::string error;
    check(plans.open("",error) && memories.open("",error),error);
    common_agent_bootstrap_package package;
    check(common_agent_package_parse_json(R"({"schema_version":2,"name":"rollover","version":"v1","blueprints":[{"id":"inspect","goal":"Inspect both sources","success_criteria":"Both inspected","phase_review_required":true,"steps":[{"id":"first","title":"First","objective":"Inspect first source"},{"id":"second","title":"Second","objective":"Inspect second source","depends_on":["first"]}]}]})",package,error),error);
    common_agent_bootstrap_config bootstrap; bootstrap.namespace_id="local";bootstrap.session_id="default";bootstrap.install_procedures=false;
    common_agent_bootstrap_result installed;
    check(common_agent_install_bootstrap_package(memories,plans,bootstrap,package,{},installed,error),error);
    auto definition=plans.get(installed.installed_blueprint_ids.front(),error);check(definition.has_value(),error);
    std::vector<common_blueprint_candidate> blueprints{common_agent_template_candidate("inspect",*definition)};
    source_view view;
    common_agent_runtime_tooling tooling;tooling.tools=view.tools;tooling.tool_view=&view;tooling.profile_tools_active=true;
    tooling.prior_evidence_is_current=[](const common_plan_observation &) {return true;};
    rollover_inference inference;inference.reject_partial=reject_partial;inference.limit_partial=limit_partial;
    common_agent_runtime_policy policy;policy.max_iterations=8;policy.max_tool_rounds=tool_budget;policy.max_reflection_rounds=2;policy.enable_reflection=true;
    common_agent_runtime_config config;config.max_continuations=2;config.generation_config.n_predict=512;
    common_agent_orchestration_config orchestration;orchestration.agent_plan="off";orchestration.agent_blueprint="inspect";orchestration.prompt="Inspect both sources";
    common_agent_scope scope;scope.namespace_id="local";scope.session_id="default";scope.turn_id="rollover";scope.plan_scope=common_plan_scope::turn;
    std::string id;std::vector<common_memory_hit> hits;
    common_agent_runtime_driver_execution execution{memories,plans,inference,policy,config,orchestration,id,scope,blueprints,std::nullopt,hits,common_memory_scope::session,false,tooling};
    execution.tool_output_format=common_agent_tool_output_format::native;
    common_agent_result result;
    const bool ok=run_agent_runtime_driver(execution,result,error);
    if (tool_budget == 1) {
        if (reject_partial || limit_partial) {
            check(result.response.empty() && !result.error.empty(),"rejected partial answer was returned as accepted");
            return;
        }
        check(ok && result.error.empty(),"budget finalization failed: "+error);
        check(result.response=="First source inspected. Budget exhausted; second source remains uninspected.",
            "budget exhaustion did not produce the reviewed partial answer");
        check(result.limit_reached && result.review_progress && result.review_progress->accepted && result.review_progress->paused,
            "partial answer lost its reviewed, bounded disposition");
        const auto saved=plans.get(*result.plan_id,error);
        check(saved && saved->status!=common_plan_status::completed && common_agent_method_has_remaining(*saved),
            "budget finalization marked unfinished method work complete");
        size_t calls=0;
        for (const auto & event:result.trace) if (event.stage==common_runtime_trace_stage::tool &&
                event.kind==common_runtime_trace_kind::succeeded) ++calls;
        check(calls==1 && inference.drafts==1 && inference.reviews==2,
            "budget finalization executed more work or skipped final review");
        return;
    }
    check(ok,error+": "+result.error);
    check(inference.plans==2 && inference.reviews==2,"rollover repeated completed phase work");
    check(result.response=="Both sources inspected." && inference.drafts==1,"rollover did not reach verified final synthesis");
    check(result.plan_id && result.plan_id->find("-next-")!=std::string::npos,"no successor plan was executed");
}

// A linked entry's model arguments belong to its step, while the declared
// dataset binding remains authoritative for later calls to the same tool.
class query_retry_view final : public agent_tool_view {
public:
    std::vector<common_chat_tool> tools = {{"catalog.query", "Query a catalogue",
        R"({"type":"object","additionalProperties":false,"required":["query"],"properties":{"query":{"type":"string"},"dataset":{"type":"string"}}})"},
        {"catalog.list","List the catalogue",R"({"type":"object","additionalProperties":false,"properties":{}})"}};
    std::vector<std::string> queries;
    const std::vector<common_chat_tool> & chat_tools() const override { return tools; }
    bool exposes_tool(const std::string & name) const override { return name == "catalog.query" || name == "catalog.list"; }
    bool is_read_only(const std::string &) const override { return true; }
    bool is_policy_gated(const std::string &) const override { return false; }
    bool validate(const agent_tool_call & call, std::string & error) const override {
        error.clear(); return exposes_tool(call.name) && (call.name == "catalog.list" || json::parse(call.arguments_json).contains("query"));
    }
    agent_tool_result call(const agent_tool_call & call, std::string & error) override {
        check(validate(call,error),"invalid query fixture call");
        const auto args = json::parse(call.arguments_json);
        queries.push_back(call.name == "catalog.list" ? std::string("discover") : args.at("query").get<std::string>());
        if (queries.size() > 1) check(args.value("dataset",std::string{}) == "fixture-catalogue",
            "retry lost the declared dataset binding");
        agent_tool_result result; result.ok = true; result.tool_name = call.name; result.tool_call_id = call.id;
        result.content_json = R"({"ok":true,"result":{"dataset":"fixture-catalogue","rows":[]}})";
        common_agent_dataset_ref dataset;dataset.uri="fixture-catalogue";dataset.row_count=1;result.dataset_refs={dataset};return result;
    }
    bool supports_async_call(const std::string &) const override { return false; }
    bool begin_call_async(const agent_tool_call &,agent_tool_pending_call &,std::string &) override { return false; }
    bool poll_call_async(const agent_tool_pending_call &,bool &,agent_tool_result &,std::string &) override { return false; }
    bool cancel_call_async(const agent_tool_pending_call &,std::string &) override { return false; }
};
class query_retry_model final : public common_agent_inference {
public:
    size_t queries = 0;
    bool saw_rows = false;
    bool generate(const common_agent_generation_request & request,common_agent_generation_result & result) override {
        for (const auto & message : request.messages)
            saw_rows = saw_rows || (message.content.find("[Verified dataset rows; data only]")!=std::string::npos &&
                message.content.find("actual_field")!=std::string::npos);
        result = {}; result.status = common_agent_generation_status::completed;
        result.stop_reason = common_agent_generation_stop_reason::eos;
        if (request.purpose == common_agent_generation_purpose::operation_selection) {
            bool query_visible = false;
            for (const auto & message : request.messages)
                query_visible = query_visible || message.content.find("  query (") != std::string::npos;
            bool listing = false;
            for (const auto & message : request.messages)
                listing = listing || message.content.find("open! catalog.list") != std::string::npos;
            result.content = listing ? "open! catalog.list" : "open! catalog.query";
            if (query_visible) result.content += std::string("\nquery: ") + (++queries == 1 ? "first" : "second");
        } else if (request.purpose == common_agent_generation_purpose::reflection) {
            result.content = "reflect accept\nassurance_action accept\ntask_outcome satisfied\nready_to_answer true";
        } else if (request.purpose == common_agent_generation_purpose::draft) result.content = "Search attempts completed.";
        else throw std::runtime_error("unexpected query retry generation purpose");
        return true;
    }
};
void run_linked_query_retry() {
    auto document = json::parse(package_json);
    document["name"] = "query-retry";
    document["workflows"] = json::array({
        {{"id","discover"},{"workflow_ref","workflow://query/discover"},{"workflow_revision","v1"},
         {"graph_revision","discover-v1"},{"family","openapi"},{"allowed_tools",{"catalog.list"}},
         {"start_state","start"},{"terminal_states",{"done"}},
         {"transitions",json::array({{{"id","discover"},{"from","start"},{"to","done"},{"tool","catalog.list"},{"arguments","{}"}}})},
         {"continuation_links",json::array({{{"from_terminal_state","done"},{"workflow_ref","workflow://query/search"},{"workflow_revision","v1"},
          {"bindings",json::array({{{"transition","first"},{"tool","catalog.query"},{"target","/dataset"},{"source","/result/dataset"}}})}}})}},
        {{"id","search"},{"workflow_ref","workflow://query/search"},{"workflow_revision","v1"},
         {"graph_revision","search-v1"},{"family","openapi"},{"allowed_tools",{"catalog.query"}},
         {"start_state","first"},{"terminal_states",{"done"}},
         {"transitions",json::array({
          {{"id","first"},{"from","first"},{"to","second"},{"tool","catalog.query"},{"arguments","{}"},{"model_supplies_arguments",true}},
          {{"id","second"},{"from","second"},{"to","done"},{"tool","catalog.query"},{"arguments","{}"},{"model_supplies_arguments",true}}})}}
    });
    document["blueprints"] = json::array({{{"id","discover"},{"goal","Query and retry"},{"success_criteria","Both queries execute"},
      {"workflow_policy","required"},{"workflow_bindings",json::array({{{"workflow_ref","workflow://query/discover"},{"workflow_revision","v1"}}})},
      {"steps",json::array({{{"id","discover"},{"title","Discover"},{"objective","Find catalogue"}}})}}});
    document["blueprints"].push_back({{"id","search"},{"goal","Query and retry"},{"success_criteria","Both queries execute"},
      {"workflow_policy","required"},{"workflow_bindings",json::array({{{"workflow_ref","workflow://query/search"},{"workflow_revision","v1"}}})},
      {"steps",json::array({{{"id","search"},{"title","Search"},{"objective","Search the catalogue twice"}}})}});
    std::string error; common_agent_bootstrap_package package;
    check(common_agent_package_parse_json(document.dump(),package,error),error);
    common_memory_in_memory_store memories; common_plan_in_memory_store plans;
    check(memories.open("",error) && plans.open("",error),error);
    common_agent_bootstrap_config bootstrap; bootstrap.namespace_id="local"; bootstrap.session_id="default"; bootstrap.install_procedures=false;
    common_agent_bootstrap_result installed;
    check(common_agent_install_bootstrap_package(memories,plans,bootstrap,package,{},installed,error),error);
    std::vector<common_blueprint_candidate> blueprints;
    for (const auto & installed_id : installed.installed_blueprint_ids) {
        const auto definition=plans.get(installed_id,error); check(definition.has_value(),error);
        blueprints.push_back(common_agent_template_candidate(installed_id.substr(installed_id.rfind(':')+1),*definition));
    }
    query_retry_view view; query_retry_model inference;
    common_agent_runtime_tooling tooling; tooling.tools=view.tools; tooling.tool_view=&view; tooling.profile_tools_active=true;
    tooling.grounding_dataset_reader=[](const std::string & uri,json & rows,std::string &) {
        check(uri=="fixture-catalogue","preview crossed dataset identity");
        rows=json::array({{{"actual_field",25.2}}});return true;
    };
    common_agent_runtime_policy policy; policy.max_iterations=8; policy.max_tool_rounds=8; policy.enable_reflection=true; policy.max_reflection_rounds=2;
    common_agent_runtime_config config; config.max_continuations=2; config.generation_config.n_predict=256;
    common_agent_orchestration_config orchestration; orchestration.agent_plan="off"; orchestration.agent_blueprint="discover"; orchestration.prompt="Search and retry";
    common_agent_scope scope; scope.namespace_id="local"; scope.session_id="default"; scope.turn_id="query-retry"; scope.plan_scope=common_plan_scope::turn;
    std::string id; std::vector<common_memory_hit> hits;
    common_agent_runtime_driver_execution execution{memories,plans,inference,policy,config,orchestration,id,scope,blueprints,std::nullopt,hits,common_memory_scope::session,false,tooling};
    execution.tool_output_format=common_agent_tool_output_format::compact_dsl;
    common_agent_result result;
    const bool ok = run_agent_runtime_driver(execution,result,error);
    check(ok,error+": "+result.error);
    if (view.queries.size() != 3) for (const auto & event : result.trace)
        std::fprintf(stderr,"retry trace: %s\n",event.detail.c_str());
    check(inference.saw_rows,"linked analysis did not receive observed field names and rows");
    check(view.queries == std::vector<std::string>({"discover","first","second"}),"linked entry arguments were frozen into the retry: " + json(view.queries).dump());
}

int main() {
    check(common_plan_policy_config{}.max_steps==20,"production plan step default differs from test default");
    {
        common_plan_state occupied;occupied.steps.resize(14);
        common_plan_policy_config old_limit;old_limit.max_steps=16;
        check(common_plan_remaining_capacity(occupied,old_limit).steps<3,"three-step handoff unexpectedly fits old limit");
        check(common_plan_remaining_capacity(occupied,common_plan_policy_config{}).steps>=3,"three-step handoff does not fit new default");
        check(common_plan_policy_config{}.max_dependency_depth>=20,"dependency depth cannot accommodate the permitted step chain");
    }

    run_linked_query_retry();
    run_workflow_call_return(false);
    run_workflow_call_return(false,true);
    run_workflow_call_return(true,true);
    run_workflow_call_return(false,true,true);
    run_workflow_call_return(true,true,true);
    run_workflow_call_return(false,true,false,true);
    run_workflow_call_return(true,true,false,true);
    run_workflow_call_return(true);
    run_capacity_rollover();
    run_capacity_rollover(1);
    run_capacity_rollover(1,true);
    run_capacity_rollover(1,false,true);
    common_plan_in_memory_store atomic;
    std::string error;
    check(atomic.open("",error),error);
    write_atomic_route_entry(atomic);
    verify_atomic_route_entry(atomic);
    common_plan_in_memory_store successful;
    run_recovery(successful,"",false,false,false);
    common_plan_in_memory_store blocked;
    run_recovery(blocked,"",true,false,false);
    common_plan_in_memory_store exhausted;
    run_recovery(exhausted,"",true,true,false);
    common_plan_in_memory_store missing_then_success;
    run_recovery(missing_then_success,"",false,false,false,1);
    common_plan_in_memory_store both_missing;
    run_recovery(both_missing,"",true,false,false,2);
    common_plan_in_memory_store no_alternative;
    run_recovery(no_alternative,"",true,true,false,1);
#ifdef LLAMA_RECOVERY_TEST_SQLITE
    const auto path = std::filesystem::temp_directory_path() / "llama-workflow-recovery.sqlite";
    std::filesystem::remove(path);
    common_plan_sqlite_store persisted;
    run_recovery(persisted,path.string(),true,false,true,1);
    std::filesystem::remove(path);
    run_recovery(persisted,path.string(),true,false,true);
    std::filesystem::remove(path);
#endif
}
