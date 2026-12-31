#pragma once
#include <string>

// Presentation and provenance for evidence retained by the shared execution path.
struct agent_execution_evidence_description {
    const char * receipt_schema;
    const char * completion_summary;
    const char * receipt_prefix;
    const char * receipt_description;
    const char * receipt_mime;
    const char * source_tool;
    const char * receipt_purpose;
    const char * receipt_summary;
    const char * receipt_derivation;
    const char * output_prefix;
    const char * output_description;
    const char * output_purpose;
    const char * output_summary;
    const char * output_derivation;
    const char * artifact_purpose;
    const char * artifact_derivation;
};

inline const agent_execution_evidence_description & agent_execution_evidence_for(const std::string & schema) {
    static const agent_execution_evidence_description skill = {
        "skill-script-execution-receipt.v1",
        "Skill script execution finished; inspect status, exit_code, logs and artifacts.",
        "skill-script-receipt-",
        "Immutable receipt for one imported skill script execution.",
        "application/vnd.llama-agent.skill-script-receipt+json",
        "skill.script.run",
        "skill_script_execution_receipt",
        "Skill script status bound to an immutable skill invocation snapshot.",
        "skill-script-execution-receipt:v1",
        "skill-script-",
        "Bounded output from one imported skill script execution.",
        "skill_script_execution_output",
        "Bounded stdout or stderr excerpt from a host-approved skill execution.",
        "skill-script-execution-output:v1",
        "skill_script_execution_artifact",
        "skill-script-execution-artifact:v1",
    };
    static const agent_execution_evidence_description development = {
        "development-execution-receipt.v1",
        "Configured development operation completed; inspect the retained receipt and output resources for source and result provenance.",
        "development-receipt-",
        "Immutable receipt for one configured development build or test execution.",
        "application/vnd.llama-agent.development-receipt+json",
        "development.build-test",
        "development_execution_receipt",
        "Configured build or test status bound to an immutable source snapshot when one was supplied.",
        "development-execution-receipt:v1",
        "development-",
        "Bounded output from one configured development build or test execution.",
        "development_execution_output",
        "Bounded stdout or stderr excerpt from a host-approved developer execution.",
        "development-execution-output:v1",
        "development_execution_artifact",
        "development-execution-artifact:v1",
    };
    return schema == "skill-script.v1" ? skill : development;
}
