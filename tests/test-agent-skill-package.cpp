#include "agent/agent-package-json.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

static void require(bool ok, const std::string & error) {
    if (!ok) throw std::runtime_error(error);
}
int main(int argc, char ** argv) {
    common_agent_bootstrap_package package;
    std::string error, encoded;
    if (argc == 2) {
        std::ifstream input(argv[1], std::ios::binary);
        require(input.good(), "cannot read converted fixture");
        std::ostringstream bytes; bytes << input.rdbuf();
        require(common_agent_package_parse_json(bytes.str(), package, error), error);
    } else {
        package.name = "skill-fixture";
        package.version = "v1";
        package.skill_bundles = nlohmann::ordered_json::parse(R"json([
            {"id":"example","metadata":{"name":"example"},"files":[
                {"path":"SKILL.md","content_base64":"",
                 "sha256":"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"}]}])json").get<std::vector<common_agent_skill_bundle>>();
    }
    require(!package.skill_bundles.empty(), "fixture has no skill bundle");
    require(common_agent_package_to_json(package, encoded, error), error);
    common_agent_bootstrap_package restored;
    require(common_agent_package_parse_json(encoded, restored, error), error);
    require(nlohmann::ordered_json(restored.skill_bundles) == nlohmann::ordered_json(package.skill_bundles), "file closure changed in roundtrip");
    restored.skill_bundles[0].files[0].path = "../escape";
    require(!common_agent_package_to_json(restored, encoded, error), "path escape accepted");
    auto extended = nlohmann::ordered_json(package.skill_bundles);
    extended[0]["future_bundle"] = {{"version", 7}};
    extended[0]["files"][0]["future_file"] = "retained";
    const auto typed = extended.get<std::vector<common_agent_skill_bundle>>();
    require(nlohmann::ordered_json(typed).dump() == extended.dump(), "wire ordering or extensions changed");
    restored = package;
    restored.skill_bundles[0].files[0].sha256 = "invalid";
    require(!common_agent_package_to_json(restored, encoded, error), "wrong file hash accepted");
    return 0;
}
