#include "tools/agent/daemon/agent-template-library.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "memory/memory-in-memory.h"
#include "plan/plan-in-memory.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>

static void check(bool ok, const std::string & error) { if(!ok) throw std::runtime_error(error); }
int main() {
    std::string error;
    common_memory_in_memory_store memories;common_plan_in_memory_store plans;
    check(memories.open("",error) && plans.open("",error),error);
    auto resources=make_agent_resource_store({"in-memory","","in-memory",""},error);check(bool(resources),error);
    const auto root=std::filesystem::temp_directory_path()/("skill-directory-"+
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto skill=root/"example";std::filesystem::create_directories(skill);
    struct cleanup {std::filesystem::path path;~cleanup(){std::error_code e;std::filesystem::remove_all(path,e);}} guard{root};
    const auto write=[&](const std::string & body){std::ofstream(skill/"SKILL.md")<<
        "---\nname: example\ndescription: Inspect evidence.\n---\n"<<body;};
    write("Use authorized evidence.");
    std::vector<common_agent_template_library_config> configs={{"skills",root.string(),"host",{},{},"skills"}};
    auto embed=[](const std::string &,std::vector<float> & v,std::string &){v={1.0f};return true;};
    common_agent_template_library_snapshot first,second,read;std::vector<common_blueprint_candidate> candidates;
    check(load_agent_template_libraries(configs,memories,plans,*resources,embed,first,candidates,error),error);
    check(first.revisions.size()==1 && candidates.size()==1,"initial skill import failed");
    check(load_agent_template_libraries(configs,memories,plans,*resources,embed,second,candidates,error),error);
    check(second.revisions.size()==1 && second.revisions[0].fingerprint==first.revisions[0].fingerprint,"unchanged skill reimported");
    std::ofstream(skill/"SKILL.md")<<"Invalid YAML";
    std::map<std::string,common_agent_bootstrap_package> packages;std::vector<std::string> diagnostics;
    check(read_agent_template_libraries(configs,memories,plans,*resources,read,packages,diagnostics,&first),error);
    check(diagnostics.empty() && read.revisions.size()==1,"method read touched mutable skill source");
    write("Use authorized evidence and report limitations.");
    check(load_agent_template_libraries(configs,memories,plans,*resources,embed,second,candidates,error),error);
    check(second.revisions.size()==2,"changed skill lost version history");
    const auto old_id=first.revisions[0].blueprints.at("example");
    check(second.skill_bundles.size()==2 && nlohmann::ordered_json(second.skill_bundles.at(old_id))==nlohmann::ordered_json(first.skill_bundles.at(old_id)),
        "updated skill changed pinned historical file bytes");
    check(second.permits(first.revisions[0].blueprints.at("example"),"local","project"),
        "update revoked the pinned historical method");
    check(candidates.size()==1 && candidates[0].persisted_id!=first.revisions[0].blueprints.at("example"),"new version not selected");
    configs[0].exclude={"example"};
    common_agent_template_library_snapshot excluded;
    check(load_agent_template_libraries(configs,memories,plans,*resources,embed,excluded,candidates,error),error);
    check(candidates.empty(),"excluded skill remains discoverable");
    check(!excluded.permits(old_id,"local","project"),"excluded historical skill remains authorized");
    const auto old_definition=plans.get(old_id,error);check(bool(old_definition),error);
    common_plan_state task;task.derived_from_plan_id=old_id;task.source_revision=old_definition->source_revision;
    check(!common_agent_template_task_allowed(task,"local","project",&excluded,error),"excluded historical task can resume");
    return 0;
}
