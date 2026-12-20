#pragma once
#include "agent/adaptation/flydelta/flydelta-teaching-material.h"

namespace flydelta_material_pool {
std::string compatibility_key(const common_flydelta_teaching_material_identity &, bool legacy = false);
std::string family_ref(const common_flydelta_teaching_material_group &, bool legacy = false);
common_agent_scope learning_scope(const common_flydelta_teaching_material_identity &);
bool legacy_store_key_matches(const std::string &, const common_flydelta_teaching_material_identity &);
bool contains_group(const common_flydelta_teaching_material_group &, const std::string &);
bool compatible(const common_flydelta_teaching_material_group &, const common_flydelta_teaching_material_identity &);
bool same_scope(const common_agent_scope &, const common_agent_scope &);
bool bind(common_flydelta_teaching_material_group &, const std::string &, const common_agent_scope &, const std::string &, std::string &);
bool source_scope(const common_flydelta_teaching_material_group &, const std::string &, common_agent_scope &);
bool bind_relation(common_flydelta_teaching_material_group &, const std::string &, const common_flydelta_teaching_relation &, std::string &);
bool merge(std::vector<common_flydelta_teaching_material_group> &, std::string & error);
}
