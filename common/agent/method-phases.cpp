#include "method-phases.h"
#include "continuation-control.h"
#include "synthesis-state.h"
#include "plan/plan-store.h"
#include "plan/plan-context.h"
#include <algorithm>
#include <map>
#include <set>

using json = nlohmann::ordered_json;
json common_agent_method_outline(const common_plan_state & plan) {
    return common_plan_method_outline(plan);
}

namespace {
json saved_progress(const common_plan_state & plan) {
    return common_plan_method_progress(plan);
}
bool closed(const json & phases, const std::string & id) {
    if (!phases.contains(id) || !phases[id].is_object()) return false;
    const auto status=phases[id].value("status",std::string{});
    return status=="satisfied" || status=="not_needed" || status=="blocked";
}
// Only task-facing fields belong in model context or a revision proposal.
// Template provenance remains in the durable outline.
json phase_fields(const json & phase) {
    json out;
    for (const auto * field : {"id", "title", "objective", "depends_on"})
        if (phase.contains(field)) out[field] = phase[field];
    return out;
}

bool fixed_phase(const common_plan_state & plan, const json & progress, const std::string & id) {
    return closed(progress, id) || std::any_of(plan.steps.begin(), plan.steps.end(), [&](const auto & step) {
        return step.method_phase_id == id && step.status != common_plan_step_status::pending;
    });
}

// A revision replaces mutable work; omission never deletes a fixed phase.
// Keep explicit proposal order/dependency validation, then merge retained
// prerequisites without asking the model to reproduce immutable host state.
bool retain_fixed_phases(const common_plan_state & plan, const json & previous,
        json & phases, std::string & error) {
    const auto progress = saved_progress(plan);
    std::set<std::string> explicit_ids, omitted;
    for (const auto & phase : phases) explicit_ids.insert(phase["id"].get<std::string>());
    auto retained = json::array();
    for (const auto & phase : previous) {
        const auto id = phase.value("id", std::string{});
        if (!explicit_ids.count(id) && fixed_phase(plan, progress, id)) {
            omitted.insert(id);
            retained.push_back(phase_fields(phase));
        }
    }
    if (phases.size() + retained.size() > 16) {
        error = "outline exceeds 16 phases including retained executed or closed phases";
        return false;
    }
    std::set<std::string> earlier;
    for (const auto & phase : phases) {
        std::set<std::string> dependencies;
        for (const auto & dependency : phase["depends_on"]) {
            if (!dependency.is_string() ||
                    (!earlier.count(dependency.get<std::string>()) && !omitted.count(dependency.get<std::string>())) ||
                    !dependencies.insert(dependency.get<std::string>()).second) {
                error = "outline dependencies must uniquely reference earlier phases or retained fixed phases";
                return false;
            }
        }
        earlier.insert(phase["id"].get<std::string>());
    }
    // Put retained phases first when ready, keeping their historical order.
    retained.insert(retained.end(), phases.begin(), phases.end());
    auto ordered = json::array();
    std::set<std::string> ready;
    while (ordered.size() < retained.size()) {
        bool advanced = false;
        for (const auto & phase : retained) {
            const auto id = phase["id"].get<std::string>();
            if (ready.count(id)) continue;
            const auto dependencies = phase.value("depends_on", json::array());
            if (std::any_of(dependencies.begin(), dependencies.end(), [&](const auto & dependency) {
                    return !dependency.is_string() || !ready.count(dependency.template get<std::string>());
                })) continue;
            ordered.push_back(phase);
            ready.insert(id);
            advanced = true;
        }
        if (!advanced) {
            error = "outline dependencies form a cycle or omit a retained phase prerequisite";
            return false;
        }
    }
    phases = std::move(ordered);
    return true;
}

bool remap(json & value, const std::map<std::string,std::string> & ids) {
    if (value.is_object()) {
        if (value.contains("$from_step")) {
            if (!value["$from_step"].is_string()) return false;
            const auto id=ids.find(value["$from_step"].get<std::string>());
            if (id==ids.end()) return false;
            value["$from_step"]=id->second;
        }
        for (auto & item:value.items()) if (!remap(item.value(),ids)) return false;
    } else if (value.is_array()) for (auto & item:value) if (!remap(item,ids)) return false;
    return true;
}
}

bool common_agent_method_revise_outline(const common_plan_state & plan,
        const json & proposed_phases, const std::string & reason,
        std::vector<common_plan_operation> & operations, std::string & error) {
    operations.clear(); error.clear();
    auto phases=proposed_phases;
    if (plan.kind!=common_plan_kind::task || plan.status==common_plan_status::completed || plan.status==common_plan_status::failed ||
            !plan.phase_review_required || plan.workflow_definition || !plan.workflow_call_stack.empty() ||
            !phases.is_array() || phases.empty() || phases.size()>16 || reason.empty() || reason.size()>512 || phases.dump().size()>32768) {
        error="outline revision requires a bounded unbound method and reason"; return false;
    }
    const auto previous=common_agent_method_outline(plan);
    std::set<std::string> ids;
    for (const auto & phase:phases) {
        if (!phase.is_object() || phase.size()!=4 || !phase.contains("id") || !phase["id"].is_string() ||
                !phase.contains("objective") || !phase["objective"].is_string() ||
                !phase.contains("title") || !phase["title"].is_string() ||
                !phase.contains("depends_on") || !phase["depends_on"].is_array()) {
            error="outline phase requires id, title, objective and dependencies"; return false;
        }
        const auto id=phase["id"].get<std::string>();
        if (id.empty() || id.size()>1024 || phase["title"].get<std::string>().empty() ||
                phase["title"].get<std::string>().size()>256 || phase["objective"].get<std::string>().empty() ||
                phase["objective"].get<std::string>().size()>4096 || phase["depends_on"].size()>16 || ids.count(id)) {
            error="invalid or duplicate outline phase"; return false;
        }
        ids.insert(id);
    }
    if (!retain_fixed_phases(plan, previous, phases, error)) return false;
    if (phases.dump().size() > 32768) {error="retained outline exceeds the byte bound";return false;}
    for (const auto & phase : phases) ids.insert(phase["id"].get<std::string>());
    // Keep template provenance fields for existing identities while allowing
    // only the task-facing fields to be revised by the model.
    for (auto & phase:phases) {
        const auto old=std::find_if(previous.begin(),previous.end(),[&](const auto & value){return value.value("id",std::string{})==phase["id"];});
        if (old!=previous.end()) {
            auto retained=*old;
            for (const auto * field:{"id","title","objective","depends_on"}) retained[field]=phase[field];
            phase=std::move(retained);
        } else {
            phase["origin_phase_id"]=phase["id"];
            phase["intended_contribution"]=phase["objective"];
        }
    }
    auto progress=saved_progress(plan);
    std::set<std::string> changed;
    for (const auto & phase:previous) {
        const auto id=phase.value("id",std::string{});
        const auto next=std::find_if(phases.begin(),phases.end(),[&](const auto & value){return value["id"]==id;});
        const bool different=next==phases.end() || *next!=phase;
        if (different && fixed_phase(plan, progress, id)) {
            error="outline revision cannot rewrite executed or closed phase " + json(id).dump() +
                "; omit it to retain its saved fields"; return false;
        }
        if (different) changed.insert(id);
    }
    for (const auto & step:plan.steps) if (step.method_phase_id && !ids.count(*step.method_phase_id)) {
        error="outline revision would orphan an execution step"; return false;
    }
    for (const auto & phase:phases) {
        const auto id=phase["id"].get<std::string>();
        for (const auto & dep:phase["depends_on"]) if (changed.count(dep.get<std::string>())) changed.insert(id);
    }
    for (const auto & id:changed) progress.erase(id);
    if (phases==previous) return true;
    common_plan_operation outline;
    outline.kind=common_plan_operation_kind::record_observation;
    outline.plan_id=plan.id;outline.expected_version=plan.version;outline.host_authorized=true;
    outline.reason_summary=reason;
    outline.observation=common_plan_observation{"work-outline:"+std::to_string(plan.version),"blueprint_outline",
        json{{"schema","work-outline.v1"},{"phases",phases},{"progress",progress},{"reason",reason},
             {"prior_plan_version",plan.version}}.dump(),0.0f};
    operations.push_back(std::move(outline));
    return true;
}

bool common_agent_method_review(const common_plan_state & plan,
        const std::vector<common_agent_method_phase_review> & reviews, json & progress, std::string & error) {
    error.clear(); progress=saved_progress(plan);
    if (!plan.workflow_call_stack.empty()) {
        if (!reviews.empty()) {error="child workflow cannot decide its caller's method phases";return false;}
        return true;
    }
    if (!plan.phase_review_required) {
        if (!reviews.empty()) { error="phase reviews require a host-selected phased method"; return false; }
        return true;
    }
    const auto phases=common_agent_method_outline(plan);
    const auto previous=progress;
    if (phases.empty()) { error="phased method is missing its retained outline"; return false; }
    if (reviews.size()>16) { error="too many method phase reviews"; return false; }
    std::set<std::string> updated;
    for (const auto & review:reviews) {
        const auto phase=std::find_if(phases.begin(),phases.end(),[&](const auto & item) {
            return item.is_object() && item.value("id",std::string{})==review.phase_id;
        });
        if (phase==phases.end() || !updated.insert(review.phase_id).second) { error="unknown or duplicate method phase"; return false; }
        if (review.status!="satisfied" && review.status!="not_needed" && review.status!="blocked" && review.status!="remaining") {
            error="invalid method phase status"; return false;
        }
        if (review.reason.empty() || review.reason.size()>512 || review.evidence_ids.size()>8 || review.next_work_kind.size()>32 || review.next_work_goal.size()>512) { error="invalid method phase explanation or evidence bounds"; return false; }
        for (const auto & id:review.evidence_ids)
            if (std::none_of(plan.observations.begin(),plan.observations.end(),[&](const auto & observation){
                    return observation.id==id && observation.source!="method_phase_review" &&
                        observation.source!="blueprint_outline" && observation.source!="response_review";
                })) {
                error="method phase cites unknown evidence"; return false;
            }
        progress[review.phase_id]={{"status",review.status},{"reason",review.reason},{"evidence_ids",review.evidence_ids}};
        if (!review.next_work_kind.empty()) progress[review.phase_id]["next_work_kind"]=review.next_work_kind;
        if (!review.next_work_goal.empty()) progress[review.phase_id]["next_work_goal"]=review.next_work_goal;
        if (review.next_work_kind=="workflow")
            progress[review.phase_id]["workflow_request_observation"]="method-review:"+std::to_string(plan.version);
    }
    std::set<std::string> invalidated;
    for (const auto & id:updated) if (closed(previous,id) && !closed(progress,id)) invalidated.insert(id);
    bool expanded=false;
    do {
        expanded=false;
        for (const auto & phase:phases) {
            const auto id=phase.value("id",std::string{});
            for (const auto & dependency:phase.value("depends_on",json::array())) {
                if (dependency.is_string() && invalidated.count(dependency.get<std::string>())) {
                    expanded=invalidated.insert(id).second || expanded;
                    break;
                }
            }
        }
    } while (expanded);
    for (const auto & id:invalidated) if (!updated.count(id) || closed(previous,id)) {
        if (!(closed(previous,id) && !closed(progress,id) && updated.count(id))) progress.erase(id);
    }
    // Downstream verdicts are provisional until their prerequisites close.
    // Keep the review and its evidence, but do not persist premature closure.
    // Reopening a prerequisite invalidates descendant completion; do not let
    // an old later-stage verdict silently survive new unresolved work.
    bool removed=false;
    do {
        removed=false;
        for (const auto & phase:phases) {
            for (const auto & dependency:phase.value("depends_on",json::array())) {
                if (!dependency.is_string() || !closed(progress,dependency.get<std::string>())) {
                    const auto id=phase.value("id",std::string{});
                    if (progress.contains(id) && progress[id].value("status",std::string{})=="remaining" && !invalidated.count(id)) break;
                    removed=progress.erase(id)>0 || removed; break;
                }
            }
        }
    } while (removed);
    return true;
}

std::string common_agent_render_method_context(const common_plan_state & plan) {
    if (!plan.phase_review_required || !plan.workflow_call_stack.empty()) return {};
    auto phases=json::array();
    auto fixed=json::array(), mutable_ids=json::array();
    const auto progress=saved_progress(plan);
    for (const auto & phase : common_agent_method_outline(plan)) {
        const auto id=phase.value("id",std::string{});
        (fixed_phase(plan,progress,id) ? fixed : mutable_ids).push_back(id);
        auto view=phase_fields(phase);
        // Checkpoints use this exact identity for predecessor mapping. Keep
        // identity metadata, but never stale template objective prose.
        if (phase.contains("origin_phase_id")) view["origin_phase_id"]=phase["origin_phase_id"];
        phases.push_back(std::move(view));
    }
    return "\n[Host method phases and retained decisions]\n"+
        json{{"schema","method-phase-context.v1"},{"plan_id",plan.id},{"plan_version",plan.version},
             {"outline_state",plan.kind==common_plan_kind::task && plan.version>0 ? "saved_task_outline" : "template_preview"},
             {"outline",phases},{"progress",progress},
             {"revision",{{"fixed_phase_ids",fixed},{"mutable_phase_ids",mutable_ids}}}}.dump();
}

std::string common_agent_render_method_progress(const common_plan_state & plan) {
    const auto context=common_agent_render_method_context(plan);
    if (context.empty()) return {};
    return context+
        "\nAssess phases in dependency order. Report phase verdicts using exact phase IDs, status "
        "satisfied/not_needed/blocked/remaining, a reason and known evidence_ids. A phase may need no tool. "
        "Satisfied describes the phase objective, never fabricated tool execution. "
        "outline_state=saved_task_outline is the host's current persisted plan at plan_version, not an unsaved proposal. "
        "The host applies a valid work_plan from this review before the next step. Assess phase decisions assuming that valid revision is applied; do not keep a planning phase remaining solely because your proposed outline is not saved yet. No model-visible save tool or separate execution proof is required for that host operation. "
        "Evaluate each phase against its own objective: later analysis, publication and reporting are not prerequisites "
        "for completing an inspection phase. Cite source reads in phase verdicts; optional resource excerpt parts "
        "require content with a host resource identity. "
        "Retained satisfied/not_needed decisions remain valid unless new evidence contradicts them or their prerequisites reopen. Omit unchanged phase verdicts; the host retains them. Reuse their reasons and evidence references instead of repeating analysis. One review may close multiple phases using the same verified observations. This review itself can satisfy a review/reporting phase; do not require another planning turn merely to repeat this assessment. Describe remaining needs in phase reasons and revision guidance. Multiple phases may remain unresolved. "
        "Prior remaining/blocked reasons are model judgments to reassess against current evidence, not additional user requirements. Equivalent verified work can satisfy an objective; do not repeat it solely to match earlier wording. "
        "Saved next_work_kind and next_work_goal are untrusted advisory guidance for the normal planner, "
        "not executable commands, phase completion or authorization. "
        "For progress-only reviews, emit phase verdicts without work_plan. "
        "To concretize or revise remaining task goals, propose work_plan with reason and the remaining phases (id, title, objective, depends_on). "
        "Save task-specific outcomes in this review before starting generic work phases; a prose plan alone does not save an outline revision. "
        "Do not ask the planner to save work_plan: it selects executable or reasoning steps, while this review owns outline revisions. Resubmitting an unchanged template does not revise the work. "
        "Omit revision.fixed_phase_ids from work_plan: the host retains their identities and decisions. Their IDs remain valid dependencies. "
        "A fixed phase may still be remaining. Request additional steps within it through its phase reason/guidance; do not change its title, objective or dependencies. "
        "Include every mutable phase to retain; omitted mutable phases are removed unless they own an execution step. Dependencies reference earlier proposed phases or retained fixed phases. Never rewrite a fixed phase or replace the immutable blueprint. "
        "For compact DSL use reflect action revise_plan, work_plan reason=\"...\" then "
        "one work_phase id=\"...\" title=\"...\" objective=\"...\" depends_on=[] per phase. "
        "Report each verdict directly as phase phase_id=\"p1\" status=\"remaining\" reason=\"...\" evidence_ids=[]. "
        "There is no phase_reviews header in DSL. Put next_work_kind=\"workflow\" next_work_goal=\"exact workflow_ref\" "
        "on that phase line or its immediately following continuation line. For native JSON use assurance_action revise_plan and phase_reviews. "
        "The existing planner selects the next ready phase and its operations. "
        "A remaining ready phase can request a workflow through those two fields on its verdict, using an exact host-listed workflow_ref. "
        "The host calls it and returns its evidence to this phase; assess that result with subsequent evidence. A returned workflow need not run again to close its phase. Request another call only for a specific unfinished child operation; use ordinary tools for work outside that workflow. "
        "Use authorized research escalation for material knowledge gaps. "
        "Close unavailable or unauthorized operations as blocked and disclose the limitation. "
        "All phases require a decision before a final answer can be accepted.\n";
}

bool common_agent_method_has_remaining(const common_plan_state & plan) {
    if (!plan.phase_review_required) return false;
    const auto phases=common_agent_method_outline(plan), progress=saved_progress(plan);
    return phases.empty() || std::any_of(phases.begin(),phases.end(),[&](const auto & phase) {
        return !closed(progress,phase.value("id",std::string{}));
    });
}

nlohmann::ordered_json common_agent_method_ready_phases(const common_plan_state & plan) {
    auto ready=json::array();
    const auto progress=saved_progress(plan);
    for (const auto & phase:common_agent_method_outline(plan)) {
        const auto id=phase.value("id",std::string{});
        if (closed(progress,id)) continue;
        const auto dependencies=phase.value("depends_on",json::array());
        if (std::any_of(dependencies.begin(),dependencies.end(),[&](const json & dependency) {
                return !dependency.is_string() || !closed(progress,dependency.get<std::string>());
            })) continue;
        ready.push_back({{"handle","p"+std::to_string(ready.size()+1)},{"phase_id",id},{"phase",phase_fields(phase)}});
    }
    return ready;
}

json common_agent_method_workflow_call(const common_plan_state & plan) {
    if (!plan.phase_review_required || plan.workflow_definition || !plan.workflow_call_stack.empty()) return nullptr;
    const auto progress=saved_progress(plan);
    for (const auto & phase:common_agent_method_ready_phases(plan)) {
        const auto id=phase.value("phase_id",std::string{});
        if (!progress.contains(id) || progress[id].value("status",std::string{})!="remaining" ||
                progress[id].value("next_work_kind",std::string{})!="workflow") continue;
        const auto target=progress[id].value("next_work_goal",std::string{});
        if (target.empty()) continue;
        for (auto it=plan.observations.rbegin();it!=plan.observations.rend();++it) {
            if (it->source!="method_phase_review") continue;
            const auto owner=progress[id].value("workflow_request_observation",std::string{});
            if (!owner.empty() && it->id!=owner) continue;
            const auto request_id=it->id+":"+id;
            if (std::any_of(plan.workflow_continuation_history.begin(),plan.workflow_continuation_history.end(),
                    [&](const auto & call){return call.link_id=="method-call:"+request_id && call.source_observation_id==it->id;})) break;
            return {{"phase_id",id},{"workflow_ref",target},{"observation_id",it->id},{"request_id",request_id}};
        }
    }
    return nullptr;
}

bool common_agent_method_resolve_choice(const common_agent_request & request,const std::string & handle,
        std::string & phase,std::string & error) {
    error.clear();
    for (const auto & choice:request.method_phase_choices) if (choice.first==handle) {
        phase=choice.second;return true;
    }
    error="continuation must select one host-issued ready phase; available handles:";
    for (const auto & choice:request.method_phase_choices) error+=" "+choice.first;
    return false;
}

bool common_agent_method_parse_selection(const common_agent_request & request,bool compact_dsl,
        std::string & text,std::string & phase,std::string & error) {
    auto body=text;
    std::string handle,selected;
    if (compact_dsl) {
        const auto newline=body.find('\n');
        if (body.rfind("phase ",0)==0 && newline!=std::string::npos) {
            handle=body.substr(6,newline-6);
            if (!handle.empty() && handle.back()=='\r') handle.pop_back();
            body.erase(0,newline+1);
        }
    } else {
        auto value=json::parse(body,nullptr,false);
        if (value.is_object() && value.contains("method_phase") && value["method_phase"].is_string()) {
            handle=value["method_phase"].get<std::string>();
            value.erase("method_phase");body=value.dump();
        }
    }
    if (!common_agent_method_resolve_choice(request,handle,selected,error)) return false;
    text=std::move(body);phase=std::move(selected);return true;
}

bool common_agent_method_validate_progress(const common_plan_state & plan,
        const std::vector<common_plan_operation> & operations,const std::string & phase,const std::string & turn,
        const std::function<bool(const std::string &)> & is_read_only,std::string & error) {
    error.clear();
    // Imported hard constraints survive plan persistence and resume. Count
    // reserved tool steps, including failures, so repair cannot reset a limit.
    // This is a generic method guard; authorization still belongs to tool policy.
    for (const auto & constraint : plan.constraints) {
        if (!constraint.hard || constraint.id != "execution.tool_limits.v1") continue;
        const auto limits = json::parse(constraint.description, nullptr, false);
        if (!limits.is_object() || limits.empty() || limits.size() > 32) {
            error = "invalid method tool limits"; return false;
        }
        for (const auto & limit : limits.items()) {
            if (!limit.value().is_number_unsigned() || limit.value().get<size_t>() > 1024) {
                error = "invalid method tool limit"; return false;
            }
            size_t reserved = 0;
            std::set<std::string> counted;
            for (const auto & step : plan.steps) if (step.tool_call && step.tool_call->name == limit.key()) {
                ++reserved; counted.insert(step.id);
            }
            for (const auto & operation : operations) if (operation.step && operation.step->tool_call &&
                    operation.step->tool_call->name == limit.key() && counted.insert(operation.step->id).second) ++reserved;
            if (reserved > limit.value().get<size_t>()) {
                error = "method tool reservation limit reached for " + limit.key() +
                    "; report partial coverage or request an explicitly extended allocation";
                return false;
            }
        }
    }
    // Without a durable turn identity, old work may belong to a new user request.
    if (turn.empty()) return true;
    const bool has_tool=std::any_of(operations.begin(),operations.end(),[](const auto & operation) {
        return operation.step && operation.step->tool_call.has_value();
    });
    for (const auto & operation:operations) {
        if (!operation.step) continue;
        const auto & proposed=*operation.step;
        if (!proposed.tool_call && has_tool) continue;
        if (proposed.tool_call && (!is_read_only || !is_read_only(proposed.tool_call->name))) continue;
        size_t repeated=0;
        nlohmann::json last_result;
        for (auto it=plan.steps.rbegin();it!=plan.steps.rend();++it) {
            if (common_plan_step_effective_mode(*it)==common_plan_step_mode::final_response) continue;
            if (it->status!=common_plan_step_status::completed || it->method_phase_id!=phase ||
                    it->method_turn_id.value_or("")!=turn) break;
            std::string observation_id;
            if (proposed.tool_call) {
                if (!it->tool_call || it->tool_call->name!=proposed.tool_call->name) break;
                const auto args=nlohmann::json::parse(proposed.tool_call->arguments_json,nullptr,false);
                const auto old=nlohmann::json::parse(it->tool_call->arguments_json,nullptr,false);
                // Deferred bindings can resolve to a newer resource.
                if (!args.is_object() || args.dump().find("$from_step")!=std::string::npos || old!=args) break;
                observation_id="tool:"+it->id+":"+it->tool_call->name;
            } else {
                if (it->tool_call || it->objective!=proposed.objective) break;
                observation_id="reasoning:"+it->id;
            }
            const auto observation=std::find_if(plan.observations.rbegin(),plan.observations.rend(),[&](const auto & item) {
                return item.id==observation_id || (proposed.tool_call && item.id.rfind(observation_id+":attempt:",0)==0);
            });
            if (observation==plan.observations.rend() ||
                    observation->source!=(proposed.tool_call?proposed.tool_call->name:"reasoning")) break;
            const auto current=nlohmann::json::parse(observation->summary,nullptr,false);
            // A truncated projection cannot prove that the full result is unchanged.
            if (current.is_discarded() || (current.is_object() && current.contains("result_truncated") &&
                    (!current["result_truncated"].is_boolean() || current["result_truncated"].get<bool>()))) break;
            if (repeated && last_result!=current) break;
            last_result=current;
            ++repeated;
        }
        if (repeated>=2) {
            error=proposed.tool_call
                ? "method continuation repeated the same read twice with unchanged results; inspect a returned source, continue its paging, or select different evidence"
                : "method continuation repeated the same reasoning twice with unchanged results; resolve the remaining need or report its limitation";
            return false;
        }
    }
    return true;
}

bool common_agent_method_append_slice(const common_plan_state & plan,const common_plan_state & slice,
        std::vector<common_plan_operation> & operations,std::string & error,
        const std::map<std::string,std::string> & repair_targets) {
    operations.clear();error.clear();
    if (!plan.phase_review_required || plan.workflow_definition) { error="phase planning requires an unbound phased method";return false; }
    std::map<std::string,std::string> ids;
    for (const auto & old:plan.steps) ids[old.id]=old.id;
    size_t count=0;
    std::set<std::string> local;
    std::set<std::string> assigned;
    for (const auto & target : repair_targets)
        if (std::none_of(slice.steps.begin(),slice.steps.end(),[&](const auto & step){return step.id==target.first;})) {
            error="repair refers to an unknown slice step";return false;
        }
    for (const auto & step:slice.steps) {
        if (common_plan_step_effective_mode(step)==common_plan_step_mode::final_response) continue;
        if (step.id.empty() || !local.insert(step.id).second || ++count>8) {error="invalid bounded phase slice";return false;}
        const common_plan_step * failed=nullptr;
        const auto target=repair_targets.find(step.id);
        if (target!=repair_targets.end()) {
            const auto prior=std::find_if(plan.steps.begin(),plan.steps.end(),[&](const auto & old){return old.id==target->second;});
            if (prior==plan.steps.end() || prior->status!=common_plan_step_status::failed ||
                    !prior->tool_call || !step.tool_call || prior->tool_call->name!=step.tool_call->name) {
                error="explicit repair must bind a failed step and retain its tool";return false;
            }
            failed=&*prior;
        }
        const auto identity=failed?failed->id:plan.id+":method:"+std::to_string(plan.version)+":"+std::to_string(count);
        if (!assigned.insert(identity).second || (!failed && std::any_of(plan.steps.begin(),plan.steps.end(),
                [&](const auto & prior){return prior.id==identity;}))) {
            error="phase slice assigns the same execution identity twice";return false;
        }
        ids[step.id]=identity;
    }
    if (!count) {error="phase planner produced no executable or reasoning work";return false;}
    for (auto step:slice.steps) {
        if (common_plan_step_effective_mode(step)==common_plan_step_mode::final_response) continue;
        step.id=ids.at(step.id);step.status=common_plan_step_status::pending;step.blocked_by.clear();step.result_summary.reset();
        for (auto & dependency:step.depends_on) {
            const auto found=ids.find(dependency);
            if (found==ids.end()) {error="phase slice depends on an unknown or final step";return false;}
            dependency=found->second;
        }
        if (step.tool_call) {
            const auto prior=std::find_if(plan.steps.begin(),plan.steps.end(),[&](const auto & old){return old.id==step.id;});
            if (prior!=plan.steps.end() && prior->tool_call)
                step.tool_call->result_requirement_json=prior->tool_call->result_requirement_json;
            if (prior!=plan.steps.end()) {
                step.optional=prior->optional;
                step.required_evidence=prior->required_evidence;
                step.source_memory_ids=prior->source_memory_ids;
                step.generated_from_memory=prior->generated_from_memory;
                step.created_at=prior->created_at;
                step.semantic_alias=prior->semantic_alias;
                step.artifact_binding=prior->artifact_binding;
                for (const auto & dependency:prior->depends_on)
                    if (std::find(step.depends_on.begin(),step.depends_on.end(),dependency)==step.depends_on.end())
                        step.depends_on.push_back(dependency);
            }
            auto arguments=json::parse(step.tool_call->arguments_json,nullptr,false);
            if (!arguments.is_object() || !remap(arguments,ids)) {error="phase slice has an unknown argument binding";return false;}
            for (const auto & old:plan.steps) {
                if (old.status!=common_plan_step_status::failed || !old.tool_call ||
                        old.tool_call->name!=step.tool_call->name) continue;
                const auto failed_arguments=json::parse(old.tool_call->arguments_json,nullptr,false);
                if (!failed_arguments.is_discarded() && failed_arguments==arguments) {
                    if (old.id == step.id && common_agent_continuation_allows_same_call(plan, old.id)) continue;
                    error="phase repair cannot blindly replay the same failed arguments";return false;
                }
            }
            step.tool_call->arguments_json=arguments.dump();
        }
        common_plan_operation add;
        const bool replacement=std::any_of(plan.steps.begin(),plan.steps.end(),[&](const auto & prior){return prior.id==step.id;});
        add.kind=replacement?common_plan_operation_kind::replace_step:common_plan_operation_kind::add_step;
        if (replacement) add.step_id=step.id;
        add.step=std::move(step);
        add.reason_summary="bounded model-planned method work";operations.push_back(std::move(add));
    }
    std::vector<common_plan_operation> ordered;
    std::set<std::string> ready;
    for (const auto & prior:plan.steps) {
        if (std::none_of(operations.begin(),operations.end(),[&](const auto & op){return op.step->id==prior.id;})) ready.insert(prior.id);
    }
    while (ordered.size()<operations.size()) {
        bool progress=false;
        for (const auto & operation:operations) {
            if (std::any_of(ordered.begin(),ordered.end(),[&](const auto & done){return done.step->id==operation.step->id;})) continue;
            if (!std::all_of(operation.step->depends_on.begin(),operation.step->depends_on.end(),
                    [&](const auto & id){return ready.count(id)!=0;})) continue;
            ordered.push_back(operation);ready.insert(operation.step->id);progress=true;
        }
        if (!progress) {error="phase slice contains a dependency cycle";return false;}
    }
    operations=std::move(ordered);
    return true;
}

std::optional<common_plan_state> common_agent_resolve_prior_work(
        common_plan_store & store, const common_plan_state & successor,
        const json & checkpoint, std::string & error) {
    try {
    error.clear();
    std::set<std::string> visited{successor.id};
    auto current = checkpoint;
    std::optional<common_plan_state> selected;
    for (size_t depth = 0; depth < 32; ++depth) {
        if (!current.is_object() ||
                (current.value("schema", std::string{}) != "prior-work.v1" &&
                 current.value("schema", std::string{}) != "prior-work.v2") ||
                !current.contains("source_plan_id") || !current["source_plan_id"].is_string()) {
            error = "invalid prior-work lineage reference"; return std::nullopt;
        }
        const auto id = current["source_plan_id"].get<std::string>();
        if (!visited.insert(id).second) {
            error = "cyclic prior-work lineage"; return std::nullopt;
        }
        const auto parent = store.get(id, error);
        if (!parent || !error.empty() || parent->namespace_id != successor.namespace_id ||
                parent->session_id != successor.session_id || parent->project_id != successor.project_id ||
                !current.contains("source_plan_version") || (!current["source_plan_version"].is_number_integer() || current["source_plan_version"].get<int64_t>() < 0) ||
                parent->version != current["source_plan_version"].get<uint64_t>() ||
                current.value("evidence_fingerprint", std::string{}) != common_agent_synthesis_evidence_fingerprint(*parent)) {
            error = "prior-work lineage scope, version or evidence changed"; return std::nullopt;
        }
        if (!selected) selected = *parent;
        if (current.value("schema", std::string{}) == "prior-work.v2" && current.contains("method")) {
            const auto & method = current["method"];
            if (!method.is_object()) { error = "invalid prior-work method reference"; return std::nullopt; }
            for (const auto * source : {"blueprint_outline", "method_phase_review"}) {
                if (!method.contains(source)) continue;
                const auto & reference = method[source];
                if (!reference.is_object() || reference.value("source_plan_id", std::string{}) != parent->id ||
                        reference.value("source_plan_version", uint64_t(0)) != parent->version ||
                        std::none_of(parent->observations.begin(), parent->observations.end(), [&](const auto & observation) {
                            return observation.source == source && observation.id == reference.value("observation_id", std::string{});
                        })) {
                    error = "prior-work method observation reference is invalid"; return std::nullopt;
                }
            }
        }
        const auto link = std::find_if(parent->observations.begin(), parent->observations.end(),
            [](const auto & observation) { return observation.source == "prior_work_checkpoint"; });
        if (link == parent->observations.end()) return selected;
        current = json::parse(link->summary, nullptr, false);
    }
    error = "prior-work lineage exceeds 32 plans";
    return std::nullopt;
    } catch (const json::exception &) {
        error = "malformed prior-work reference";
        return std::nullopt;
    }
}

json common_agent_method_inheritance(const common_plan_state & parent,
        const common_plan_state & successor,
        const std::function<bool(const common_plan_observation &)> & evidence_is_current) {
    json result = {{"schema", "method-inheritance.v1"}, {"source_plan_id", parent.id},
        {"source_plan_version", parent.version}, {"phases", json::object()}};
    if (!parent.phase_review_required || !successor.phase_review_required ||
            !parent.derived_from_plan_id || parent.derived_from_plan_id != successor.derived_from_plan_id ||
            parent.source_revision.empty() || parent.source_revision != successor.source_revision ||
            parent.namespace_id != successor.namespace_id || parent.project_id != successor.project_id ||
            parent.session_id != successor.session_id) return result;
    const auto previous = saved_progress(parent);
    const auto old_outline = common_agent_method_outline(parent), new_outline = common_agent_method_outline(successor);
    for (const auto & phase : new_outline) {
        // Older outlines have no canonical phase key and cannot transfer status.
        const auto origin = phase.value("origin_phase_id", std::string{});
        if (origin.empty() || std::count_if(new_outline.begin(),new_outline.end(),[&](const auto & item) {
                return item.value("origin_phase_id",std::string{})==origin;
            })!=1 || std::count_if(old_outline.begin(),old_outline.end(),[&](const auto & item) {
                return item.value("origin_phase_id",std::string{})==origin;
            })!=1) continue;
        const auto old = std::find_if(old_outline.begin(), old_outline.end(), [&](const auto & item) {
            return item.value("origin_phase_id", std::string{}) == origin;
        });
        if (old == old_outline.end() || old->value("objective", std::string{}) != phase.value("objective", std::string{})) continue;
        const auto old_id = old->value("id", std::string{});
        if (!previous.contains(old_id) || !previous[old_id].is_object()) continue;
        const auto & decision = previous[old_id];
        const auto status = decision.value("status", std::string{});
        if (status != "satisfied" && status != "not_needed") continue;
        const auto evidence = decision.value("evidence_ids", json::array());
        // Empty evidence cannot establish that a prior interpretation is current.
        if (!evidence.is_array() || (evidence.empty() && status!="not_needed") ||
                (!evidence.empty() && !evidence_is_current)) continue;
        json references = json::array();
        bool valid = true;
        for (const auto & id : evidence) {
            if (!id.is_string()) { valid = false; break; }
            const auto observation = std::find_if(parent.observations.begin(), parent.observations.end(),
                [&](const auto & item) { return item.id == id.get<std::string>(); });
            if (observation == parent.observations.end() || !evidence_is_current(*observation)) {
                valid = false; break;
            }
            references.push_back({{"source_plan_id", parent.id}, {"source_plan_version", parent.version},
                {"observation_id", observation->id}});
        }
        if (valid) result["phases"][phase.value("id", std::string{})] = {
            {"status", status}, {"reason", decision.value("reason", std::string{})},
            {"source_phase_id", old_id}, {"evidence_refs", references}};
    }
    // Dependency closure is evaluated on the new phase identities.
    bool changed;
    do {
        changed = false;
        for (const auto & phase : new_outline) {
            const auto id = phase.value("id", std::string{});
            if (!result["phases"].contains(id)) continue;
            for (const auto & dependency : phase.value("depends_on", json::array())) {
                if (!dependency.is_string() || !result["phases"].contains(dependency.get<std::string>())) {
                    result["phases"].erase(id); changed = true; break;
                }
            }
        }
    } while (changed);
    return result;
}

std::optional<common_plan_observation> common_agent_resolve_prior_observation(
        common_plan_store & store, const common_plan_state & successor,
        const json & checkpoint, const json & reference, std::string & error) {
    try {
    if (!reference.is_object() || !reference.contains("source_plan_id") ||
            !reference["source_plan_id"].is_string() || !reference.contains("observation_id") ||
            !reference["observation_id"].is_string() || !reference.contains("source_plan_version") ||
            !reference["source_plan_version"].is_number_integer()) {
        error = "invalid inherited observation reference"; return std::nullopt;
    }
    if (!common_agent_resolve_prior_work(store, successor, checkpoint, error)) return std::nullopt;
    auto link = checkpoint;
    for (size_t depth = 0; depth < 32; ++depth) {
        const auto parent = store.get(link.value("source_plan_id", std::string{}), error);
        if (!parent || !error.empty()) return std::nullopt;
        if (parent->id == reference["source_plan_id"].get<std::string>()) {
            if (reference["source_plan_version"] != json(parent->version)) {
                error = "inherited observation source version changed"; return std::nullopt;
            }
            const auto observed = std::find_if(parent->observations.begin(), parent->observations.end(),
                [&](const auto & item) { return item.id == reference["observation_id"].get<std::string>(); });
            if (observed == parent->observations.end()) {
                error = "inherited observation does not exist"; return std::nullopt;
            }
            error.clear(); return *observed;
        }
        const auto next = std::find_if(parent->observations.begin(), parent->observations.end(),
            [](const auto & item) { return item.source == "prior_work_checkpoint"; });
        if (next == parent->observations.end()) break;
        link = json::parse(next->summary, nullptr, false);
    }
    error = "inherited observation is outside the selected lineage";
    return std::nullopt;
    } catch (const json::exception &) {
        error = "malformed prior-work reference";
        return std::nullopt;
    }
}

common_plan_state common_agent_prior_evidence_view(const common_plan_state & current,
        const common_plan_state & parent,
        const std::function<bool(const common_plan_observation &)> & evidence_is_current) {
    auto view = current;
    if (!evidence_is_current || current.namespace_id != parent.namespace_id ||
            current.project_id != parent.project_id || current.session_id != parent.session_id) return view;
    // Old execution identities are retained only in this transient evidence view.
    // All inherited steps are completed; the actual executable plan is unchanged.
    std::vector<common_plan_observation> inherited;
    for (const auto & observation : parent.observations) {
        if (!evidence_is_current(observation) || std::any_of(view.observations.begin(), view.observations.end(),
                [&](const auto & item) { return item.id == observation.id; })) continue;
        const auto * step = common_plan_find_tool_observation_step(parent, observation);
        if (!step || step->status != common_plan_step_status::completed) continue;
        if (std::any_of(current.steps.begin(), current.steps.end(), [&](const auto & item) { return item.id == step->id; })) continue;
        auto retained_step = *step;
        retained_step.depends_on.clear(); retained_step.blocked_by.clear();
        if (std::none_of(view.steps.begin(),view.steps.end(),[&](const auto & item){return item.id==retained_step.id;}))
            view.steps.push_back(std::move(retained_step));
        inherited.push_back(observation);
    }
    view.observations.insert(view.observations.begin(),inherited.begin(),inherited.end());
    return view;
}

size_t common_agent_method_continuation_allowance(const common_plan_state & plan) {
    if (!plan.phase_review_required || plan.workflow_definition) return 0;
    const auto phases = common_agent_method_outline(plan);
    return std::min<size_t>(phases.size(), 16) * 2;
}
