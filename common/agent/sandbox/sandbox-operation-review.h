#pragma once

// Pure review projection of a resolved request. Callers must validate policy
// and source snapshot bytes before requesting approval; this grants no access.
#include "sandbox-policy.h"

inline common_agent_prepared_operation common_agent_prepare_sandbox_operation(
        const common_agent_sandbox_request & request, const common_agent_sandbox_policy & policy) {
    using json = nlohmann::ordered_json;
    const auto limits = [](const common_agent_sandbox_limits & value) {
        return json{{"timeout_ms", value.timeout_ms}, {"memory_bytes", value.memory_bytes}, {"cpu_count", value.cpu_count},
            {"process_count", value.process_count}, {"max_output_bytes", value.max_output_bytes}, {"max_input_resource_bytes", value.max_input_resource_bytes}};
    };
    json resources = json::array();
    for (const auto & resource : request.workspace.input_resources) resources.push_back(resource.uri);
    common_agent_prepared_operation prepared;
    prepared.identity = {{"host", request.review_context}, {"operation_id", request.operation_id}, {"logical_target", request.logical_target},
        {"result_schema",request.result_schema}, {"configuration", request.requested_configuration}, {"test_filter", request.requested_test_filter},
        {"execution_class", request.execution_class}, {"image", (request.image.empty() ? policy.image : request.image)}, {"program", request.command.program},
        {"arguments", request.command.arguments}, {"working_directory", request.command.working_directory},
        {"source_path", request.workspace.source_path}, {"writable_path", request.workspace.writable_path}, {"artifact_path", request.workspace.artifact_path},
        {"source_snapshot", request.workspace.source_snapshot_uri}, {"source_snapshot_sha256", request.workspace.source_snapshot_sha256},
        {"resources", resources}, {"limits", limits(request.limits)}, {"network", int(request.network)}, {"filesystem", int(request.filesystem)},
        {"artifacts", {{"collect", request.artifacts.collect}, {"max_bytes", request.artifacts.max_bytes}, {"paths", request.artifacts.paths}}},
        {"policy", {{"class", policy.execution_class}, {"image", policy.image}, {"limits", limits(policy.limits)},
            {"network", int(policy.network)}, {"filesystem", int(policy.filesystem)}, {"allow_artifacts", policy.allow_artifacts}}}};
    prepared.presentation = {{"target", request.logical_target}, {"configuration", request.requested_configuration}, {"test_filter", request.requested_test_filter},
        {"program", request.command.program}, {"arguments", request.command.arguments}, {"image", (request.image.empty() ? policy.image : request.image)},
        {"source_snapshot", request.workspace.source_snapshot_uri}, {"source_snapshot_sha256", request.workspace.source_snapshot_sha256}};
    return prepared;
}
