#include "agent/agent-package-json.h"
#include "agent/agent-inference.h"
#include "tools/agent/daemon/agent-template-library.h"
#include "tools/agent/host/agent-skill-conversion.h"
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
    std::string source_bytes;
    check(agent_convert_skill_directory(root.string(),"skills",source_bytes,error),error);
    common_agent_bootstrap_package source_package;
    check(common_agent_package_parse_json(source_bytes,source_package,error),error);
    int descriptions_generated=0;
    const auto generate=[&](const common_agent_generation_request & request,common_agent_generation_result & result,std::string &) {
        ++descriptions_generated;
        check(request.messages[1].content=="Use authorized evidence and report limitations.","inference did not receive complete instructions");
        result.content=R"({"goal":"Inspect evidence and disclose limitations","steps":[{"id":"inspect","title":"Inspect evidence","objective":"Use authorized evidence","depends_on":[],"source_quote":"Use authorized evidence"},{"id":"report","title":"Report limitations","objective":"Report limitations","depends_on":["inspect"],"source_quote":"report limitations."}]})";
        return true;
    };
    auto described=source_package;
    check(agent_describe_skill_package(described,*resources,"test-profile",generate,error),error);
    check(described.blueprints[0].steps.size()==2 && described.version!=source_package.version,"descriptive steps were not versioned");
    auto cached=source_package;
    check(agent_describe_skill_package(cached,*resources,"test-profile",generate,error),error);
    check(descriptions_generated==1 && cached.version==described.version,"unchanged import reran inference");
    auto different_model=source_package;
    check(agent_describe_skill_package(different_model,*resources,"changed-profile",generate,error),error);
    check(descriptions_generated==2 && different_model.version!=described.version,"model change reused an old generated version");
    auto repaired=source_package;int repair_attempts=0;
    const auto repairable=[&](const common_agent_generation_request & request,common_agent_generation_result & result,std::string & failure) {
        if (++repair_attempts==1) {result.content=R"({"goal":"Inspect evidence","steps":[]})";return true;}
        check(request.messages.size()==4 && request.messages.back().content.find("Validation failed")!=std::string::npos,"repair omitted validation feedback");
        return generate(request,result,failure);
    };
    check(agent_describe_skill_package(repaired,*resources,"repair-profile",repairable,error),error);
    check(repair_attempts==2 && repaired.blueprints[0].steps.size()==2,"bounded generation repair failed");
    auto wrapped=source_package;
    wrapped.procedures[0].content="Use authorized\n   evidence and report limitations.";
    const auto reflowed=[](const common_agent_generation_request &,common_agent_generation_result & result,std::string &) {
        result.content=R"({"goal":"Inspect evidence","steps":[{"id":"inspect","title":"Inspect","objective":"Use authorized evidence","depends_on":[],"source_quote":"Use authorized evidence"}]})";return true;
    };
    check(agent_describe_skill_package(wrapped,*resources,"wrapped-profile",reflowed,error),error);
    check(wrapped.procedures[0].content=="Use authorized\n   evidence and report limitations.","quote matching changed original instructions");
    auto rejected=source_package;
    const auto unsupported=[](const common_agent_generation_request &,common_agent_generation_result & result,std::string &) {
        result.content=R"({"goal":"Invented","steps":[{"id":"invent","title":"Invent","objective":"Invent","depends_on":[],"source_quote":"not in the source"}]})";return true;
    };
    check(!agent_describe_skill_package(rejected,*resources,"bad-profile",unsupported,error),"unsupported generated step was accepted");
    check(rejected.version==source_package.version,"rejected generation changed the package");
    check(error.find("rejected quote: not in the source")!=std::string::npos,"source rejection omitted the offending quote");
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
