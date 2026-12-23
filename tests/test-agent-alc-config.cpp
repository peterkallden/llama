#include "tools/agent/host/agent-host-config.h"
#include "tools/agent/daemon/agent-daemon-adapter.h"
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << error << '\n'; return 1; } } while (false)

int main() {
    using json = nlohmann::ordered_json;
    agent_host_config config;
    std::string error;
    CHECK(parse_agent_host_config_json(json::object(), config, error));
    CHECK(!config.adaptation_alc_enabled);
    CHECK(config.adaptation_review.mode == "collect_only");
    CHECK(config.adaptation_source_class == "natural_observation");
    CHECK(agent_host_config_to_json(config)["runtime"]["adaptation"]["alc"]["enabled"] == false);
    json doc = {
        {"model", {{"backend", "server-context"}}},
        {"models", {{"schema_version", 1}, {"directory", "models"},
            {"bases", {{"base", {{"kind", "generation"}, {"backend", "server-context"}, {"path", "model.gguf"}}}}},
            {"profiles", {{"agent", {{"base", "base"}, {"context_size", 2048}, {"load", "resident"}}}}},
            {"routing", {{"default_profile", "agent"}}}}},
        {"runtime", {{"adaptation", {{"alc", {{"enabled", true}, {"artifact", "/deployment/alc.json"},
            {"artifact_sha256", std::string(64, 'a')}}}}}}}
    };
    CHECK(parse_agent_host_config_json(doc, config, error));
    CHECK(config.adaptation_review.mode == "always_train");
    // Partial policies inherit the activation-dependent default.
    doc["runtime"]["adaptation"]["review"] = {{"min_confidence",0.8}};
    CHECK(parse_agent_host_config_json(doc,config,error));
    CHECK(config.adaptation_review.mode == "always_train");
    for (const auto * mode : {"ask", "collect_only", "always_train"}) {
        doc["runtime"]["adaptation"]["review"]["mode"] = mode;
        CHECK(parse_agent_host_config_json(doc,config,error));
        CHECK(config.adaptation_review.mode == mode);
    }
    doc["runtime"]["adaptation"].erase("review");
    CHECK(parse_agent_host_config_json(doc,config,error));
    CHECK(validate_agent_host_config(config, error));
    agent_host_config roundtrip;
    CHECK(parse_agent_host_config_json(agent_host_config_to_json(config), roundtrip, error));
    CHECK(roundtrip.adaptation_review.mode == "always_train");
    CHECK(roundtrip.adaptation_alc_enabled && roundtrip.adaptation_alc_artifact == config.adaptation_alc_artifact);
    CHECK(roundtrip.adaptation_alc_artifact_sha256 == config.adaptation_alc_artifact_sha256);
    daemon_options options;
    apply_agent_host_config_to_daemon_options(config, options);
    CHECK(options.adaptation_review.mode == "always_train");
    CHECK(options.adaptation_alc_enabled && options.adaptation_alc_artifact == config.adaptation_alc_artifact);
    auto invalid = config;
    invalid.adaptation_alc_artifact.clear(); CHECK(!validate_agent_host_config(invalid, error));
    invalid = config; invalid.adaptation_alc_artifact_sha256 = "bad"; CHECK(!validate_agent_host_config(invalid, error));
    invalid = config; invalid.adaptation_source_class = "invented"; CHECK(!validate_agent_host_config(invalid, error));
    invalid = config; invalid.adaptation_flydelta_enabled = true; CHECK(!validate_agent_host_config(invalid, error));
    invalid = config; invalid.adaptation_capture = true; CHECK(validate_agent_host_config(invalid, error));
    invalid = config; invalid.model_catalog = {}; CHECK(!validate_agent_host_config(invalid, error));
    invalid.adaptation_alc_enabled = false; CHECK(validate_agent_host_config(invalid, error));
    // Disabled configuration neither validates nor opens a deployment artifact.
    doc["runtime"]["adaptation"]["alc"] = {{"enabled", false}, {"artifact", "/missing/file"}, {"artifact_sha256", "unused"}};
    CHECK(parse_agent_host_config_json(doc, config, error));
    CHECK(validate_agent_host_config(config, error));
    CHECK(config.adaptation_review.mode == "collect_only");
    doc["runtime"]["adaptation"]["review"] = {{"mode","ask"},{"partition","train"},
        {"min_confidence",0.8},{"stages",{{"reasoning",{{"min_confidence",0.9},{"min_reuse",0.7}}}}}};
    CHECK(parse_agent_host_config_json(doc,config,error));
    CHECK(config.adaptation_review.mode == "ask");
    CHECK(parse_agent_host_config_json(agent_host_config_to_json(config),roundtrip,error));
    CHECK(common_learning_review_policy_json(roundtrip.adaptation_review) == common_learning_review_policy_json(config.adaptation_review));
    apply_agent_host_config_to_daemon_options(config,options);
    CHECK(options.adaptation_review.mode == "ask");
    doc["runtime"]["adaptation"]["review"]["mode"] = "invalid";
    CHECK(!parse_agent_host_config_json(doc,config,error));
    doc["runtime"]["adaptation"].erase("review");
    doc["runtime"]["adaptation"]["alc"] = "invalid";
    CHECK(!parse_agent_host_config_json(doc, config, error));
    return 0;
}
