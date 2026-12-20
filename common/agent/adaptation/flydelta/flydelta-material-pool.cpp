#include "agent/adaptation/flydelta/flydelta-material-pool.h"
#include "hash/hash.h"

#include <algorithm>

namespace flydelta_material_pool {
namespace {

void part(std::string & result, const std::string & value) {
    result += std::to_string(value.size()) + ":" + value + "|";
}
template<class T> void append(std::vector<T> & target, const T & value) {
    if (std::find(target.begin(), target.end(), value)==target.end()) target.push_back(value);
}
} // namespace

std::string compatibility_key(const common_flydelta_teaching_material_identity & identity, bool legacy) {
    std::string error;
    if (!common_flydelta_teaching_material_identity_validate(identity, error)) return {};
    std::string key = legacy ? "" : "model-learning-v2|";
    for (const auto * value : {&identity.model_profile_fingerprint,&identity.tokenizer_fingerprint,
            &identity.template_fingerprint,&identity.capture_layout_revision,&identity.execution_context_fingerprint}) part(key,*value);
    if (legacy) part(key,identity.scope_fingerprint);
    part(key,identity.verifier_revision);
    return key;
}

std::string family_ref(const common_flydelta_teaching_material_group & group, bool legacy) {
    auto key = (legacy ? compatibility_key(group.identity, true) : compatibility_key(group.identity)) + "\n" +
        group.teaching_key + "\n" + group.behavior_key + (group.positive_only ? "\npositive_only" : "");
    if (legacy) key += "\nscope-v2\n" + group.scope.namespace_id + "\n" + group.scope.project_id + "\n" + group.scope.session_id;
    return "flydelta://teaching-material/" + hash_sha256_hex(key.data(), key.size());
}

common_agent_scope learning_scope(const common_flydelta_teaching_material_identity & identity) {
    common_agent_scope scope;
    scope.namespace_id = "model-learning";
    scope.session_id = "shared";
    const auto key = compatibility_key(identity);
    scope.project_id = hash_sha256_hex(key.data(), key.size());
    return scope;
}

bool legacy_store_key_matches(const std::string & key, const common_flydelta_teaching_material_identity & identity) {
    const std::vector<std::string> expected = {identity.model_profile_fingerprint, identity.tokenizer_fingerprint,
        identity.template_fingerprint, identity.capture_layout_revision, identity.execution_context_fingerprint,
        identity.scope_fingerprint, identity.verifier_revision};
    size_t cursor = 0;
    for (size_t index = 0; index < expected.size(); ++index) {
        const auto colon = key.find(':', cursor);
        if (colon == std::string::npos || colon == cursor || colon - cursor > 3) return false;
        size_t length = 0;
        for (size_t digit = cursor; digit < colon; ++digit) {
            if (key[digit] < '0' || key[digit] > '9') return false;
            length = length * 10 + static_cast<size_t>(key[digit] - '0');
        }
        if (length == 0 || length > 512 || colon + 1 + length >= key.size() || key[colon + 1 + length] != '|') return false;
        if (index != 5 && key.substr(colon + 1, length) != expected[index]) return false;
        cursor = colon + length + 2;
    }
    return cursor == key.size();
}

bool contains_group(const common_flydelta_teaching_material_group & group, const std::string & reference) {
    return group.group_ref==reference || std::find(group.legacy_group_refs.begin(),group.legacy_group_refs.end(),reference)!=group.legacy_group_refs.end();
}

bool compatible(const common_flydelta_teaching_material_group & group,const common_flydelta_teaching_material_identity & identity) {
    return group.compatibility_key==compatibility_key(identity,!group.model_wide);
}

bool same_scope(const common_agent_scope & a,const common_agent_scope & b) {
    return a.namespace_id==b.namespace_id && a.project_id==b.project_id && a.session_id==b.session_id && a.turn_id==b.turn_id;
}

bool bind(common_flydelta_teaching_material_group & group,const std::string & reference,const common_agent_scope & scope,
        const std::string & owner, std::string & error) {
    if (reference.empty()) return true;
    if (reference.size()>512 || owner.empty() || owner.size()>512 || scope.namespace_id.empty() || scope.session_id.empty() ||
            scope.namespace_id.size()>512 || scope.project_id.size()>512 || scope.session_id.size()>512 || scope.turn_id.size()>512) {
        error="FlyDelta material source provenance is invalid";return false;
    }
    for (auto & source:group.source_scopes) {
        if (source.reference!=reference || source.owner_relation_ref!=owner) continue;
        if (same_scope(source.scope, scope)) return true;
        // v1 snapshots did not retain per-turn provenance. Hydration may fill
        // that missing turn, but may never change its namespace/session/project.
        if (source.scope.namespace_id==scope.namespace_id && source.scope.project_id==scope.project_id &&
                source.scope.session_id==scope.session_id && (source.scope.turn_id.empty() || scope.turn_id.empty())) {
            if (source.scope.turn_id.empty()) source.scope.turn_id=scope.turn_id;
            return true;
        }
    }
    if (group.source_scopes.size()>=8192) {error="FlyDelta material provenance budget exceeded";return false;
    }
    group.source_scopes.push_back({reference, owner, scope});
    return true;
}

bool source_scope(const common_flydelta_teaching_material_group & group,const std::string & reference,common_agent_scope & scope) {
    bool found=false;
    for (const auto & source:group.source_scopes) if (source.reference==reference) {
        if (found && !same_scope(scope, source.scope)) return false;
        scope = source.scope;
        found = true;
    }
    return found;
}

bool bind_relation(common_flydelta_teaching_material_group & group,const std::string & reference,
        const common_flydelta_teaching_relation & relation,std::string & error) {
    if (!bind(group, reference, relation.scope, reference, error)) return false;
    for (const auto * ref:{&relation.baseline_ref,&relation.conditioned_ref,&relation.control_ref,&relation.verifier_ref,
            &relation.evidence_ref,&relation.contrast_ref,&relation.procedure_ref,&relation.blueprint_ref}) {
        if (!bind(group,*ref,relation.scope,reference,error)) return false;
    }
    return true;
}

bool merge(std::vector<common_flydelta_teaching_material_group> & groups, std::string & error) {
    auto originals=groups;
    for (const auto & old:originals) if (!old.model_wide) {
        auto global = old;
        global.model_wide = true;
        global.group_ref = family_ref(old);
        global.compatibility_key = compatibility_key(old.identity);
        global.scope = learning_scope(old.identity);
        global.legacy_group_refs = {old.group_ref};
        auto it=std::find_if(groups.begin(),groups.end(),[&](const auto & g) {return g.model_wide && g.group_ref==global.group_ref;});
        if (it == groups.end()) {
            groups.push_back(std::move(global));
            continue;
        }
        append(it->legacy_group_refs,old.group_ref);
        for (const auto & r:old.relation_refs) append(it->relation_refs,r);
        for (const auto & r:old.pending_relation_refs) if (std::find(it->relation_refs.begin(),it->relation_refs.end(),r)==it->relation_refs.end()) append(it->pending_relation_refs,r);
        for (const auto & r:old.trajectory_refs) append(it->trajectory_refs,r);
        for (const auto & source:old.source_scopes) {
            if (!bind(*it,source.reference,source.scope,source.owner_relation_ref,error)) return false;
        }
        for (const auto & entry:old.layer_trajectories) {
            const auto existing=std::find_if(it->layer_trajectories.begin(),it->layer_trajectories.end(),[&](const auto & value) {return value.layer_index==entry.layer_index && value.relation_ref==entry.relation_ref && value.capture_set_ref==entry.capture_set_ref;});
            if (existing==it->layer_trajectories.end()) it->layer_trajectories.push_back(entry);
            else if (existing->trajectory_ref!=entry.trajectory_ref) {
                error="FlyDelta legacy layer material conflicts with the shared pool";return false;
            }
        }
        it->minimum_relations=std::max(it->minimum_relations,old.minimum_relations);
        it->minimum_trajectories=std::max(it->minimum_trajectories,old.minimum_trajectories);
        it->relation_set_ready=it->relation_refs.size()>=it->minimum_relations;
        it->trajectory_material_ready=it->trajectory_refs.size()>=it->minimum_trajectories;
    }
    for (auto & group : groups) {
        group.pending_relation_refs.erase(std::remove_if(group.pending_relation_refs.begin(),group.pending_relation_refs.end(),
            [&](const auto & ref) {return std::find(group.relation_refs.begin(),group.relation_refs.end(),ref)!=group.relation_refs.end();}),group.pending_relation_refs.end());
        if (group.relation_refs.size()>128 || group.pending_relation_refs.size()>128 || group.trajectory_refs.size()>128 ||
                group.layer_trajectories.size()>4096 || group.source_scopes.size()>8192 || group.legacy_group_refs.size()>128) {
            error="FlyDelta merged learning material exceeds its bounded storage budget";return false;
        }
    }
    return true;
}
} // namespace flydelta_material_pool
