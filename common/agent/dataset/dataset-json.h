#pragma once
#include "agent/dataset/dataset-contract.h"

// Descriptor JSON is host-only. Model-facing callers use compact references.
nlohmann::ordered_json common_agent_dataset_descriptor_to_json(const common_agent_dataset_descriptor & descriptor);
bool common_agent_dataset_descriptor_from_json(const nlohmann::ordered_json & value,
    common_agent_dataset_descriptor & descriptor, std::string & error);
nlohmann::ordered_json common_agent_dataset_ref_json_schema(
    common_agent_dataset_ref_json_projection projection = common_agent_dataset_ref_json_projection::compact);
nlohmann::ordered_json common_agent_dataset_descriptor_json_schema();
