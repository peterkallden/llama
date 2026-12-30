#pragma once
#include "agent/tooling/adapters/adapter-bindings.h"
#include "agent/tooling/catalog/tool-catalog.h"
#include "agent/tooling/registry/tool-registry.h"

bool common_try_register_file_record_adapter(const common_tool_definition &,
                                             const common_native_tool_bindings &,
                                             common_tool_registry &,
                                             bool &        installed,
                                             std::string & error);
// Common virtual-source dispatch before backend-specific stored-row execution.
// A false return means the descriptor belongs to another provider.
bool common_dispatch_file_record_operation(const common_native_tool_bindings &,
                                           const std::string &            operation,
                                           const nlohmann::ordered_json & arguments,
                                           common_tool_execution_result & result);
