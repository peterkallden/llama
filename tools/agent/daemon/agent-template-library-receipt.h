#pragma once
#include "agent-template-library.h"
namespace agent_template_library_detail {
constexpr size_t max_package_bytes = 32 * 1024 * 1024;
constexpr size_t max_receipt_bytes = 4 * max_package_bytes;
common_agent_bootstrap_config installation(const common_agent_template_library_manifest & manifest);
bool verify(const common_agent_bootstrap_package & package, const common_agent_template_library_manifest & manifest,
        common_memory_store & memories, common_plan_store & plans, std::string & error);
std::string fingerprint(const common_agent_template_library_config & config, const std::string & canonical);
struct verified_library_package {
    common_agent_bootstrap_package package;
    std::string canonical;
};
bool decode_receipt_package(const nlohmann::ordered_json & envelope,
        const common_agent_template_library_config & config,
        const common_agent_template_library_manifest & manifest,
        verified_library_package & result, std::string & error);
}
