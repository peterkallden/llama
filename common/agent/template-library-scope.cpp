#include "template-library.h"

// Scope checks depend only on the verified immutable snapshot, not runtime stores.
bool common_agent_template_library_available(const common_agent_template_library_manifest & m,
        const std::string & ns,const std::string & project) {
    return !ns.empty() && (m.level=="host" || (m.namespace_id==ns &&
        (m.level=="namespace" || (m.level=="project" && !project.empty() && m.project_id==project))));
}
const common_agent_template_library_manifest * common_agent_template_library_snapshot::find(const std::string & id) const {
    for(const auto & m:revisions) {
        if(m.workflows.count(id)||m.procedures.count(id))return &m;
        for(const auto & b:m.blueprints)if(b.second==id)return &m;
    }
    return nullptr;
}
bool common_agent_template_library_snapshot::permits(const std::string & id,const std::string & ns,const std::string & project) const {
    const auto * m=find(id);
    if (!m) return false;
    const auto excluded=excluded_skills.find(m->library_id);
    if (excluded!=excluded_skills.end()) for (const auto & blueprint:m->blueprints)
        if (blueprint.second==id && excluded->second.count(blueprint.first)) return false;
    return common_agent_template_library_available(*m,ns,project);
}
bool common_agent_template_library_snapshot::same_revision(const std::string & left,const std::string & right) const {
    const auto * l=find(left);const auto * r=find(right);return l && r && l->library_id==r->library_id && l->fingerprint==r->fingerprint;
}
