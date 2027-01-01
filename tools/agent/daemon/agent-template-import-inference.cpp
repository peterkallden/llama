#include "agent-template-import-inference.h"
#include "agent-daemon-adapter.h"
#include "../runtime/agent-runtime-session.h"
#include "../runtime/agent-model-loaders.h"
#include "../runtime/agent-server-context-host.h"
#include "../runtime/agent-model-residency.h"
namespace {
class import_inference_session {
public:
    import_inference_session(const daemon_options & configured,
            std::shared_ptr<common_agent_runtime_model_residency> resident,
            agent_resource_store & store)
        : options(configured), resources(store), residency(std::move(resident)) {}

    ~import_inference_session() {
        session.reset();
        if (residency && handle.valid()) {
            std::string ignored;
            residency->release(handle, ignored);
        }
    }

    bool describe(common_agent_bootstrap_package & package, std::string & e) {
        if (package.skill_bundles.empty()) return true;
        std::string model_key;
        if (residency) {
            if (!common_agent_model_catalog_resolve_profile(residency->catalog(),options.model_profile,selection,e)) return false;
            model_key=common_agent_model_selection_cache_key(selection);
        } else model_key="legacy:"+options.model+":"+std::to_string(options.context_size);
        return agent_describe_skill_package(package, resources, model_key,
            [this](const common_agent_generation_request & request,
                    common_agent_generation_result & result, std::string & error) {
                return generate(request, result, error);
            }, e);
    }

private:
    bool generate(const common_agent_generation_request & request,
            common_agent_generation_result & result, std::string & failure) {
        if (!session.active_inference_session()) {
            common_agent_inference_options inference_options;
            inference_options.model=options.model;inference_options.mmproj=options.mmproj;
            inference_options.n_gpu_layers=options.n_gpu_layers;inference_options.n_threads=options.n_threads;
            inference_options.context_size_tokens=options.context_size;
            if (residency) {
                if (!residency->acquire(options.model_profile,handle,failure)) return false;
                inference_options.context_size_tokens=selection.context_size_tokens ? selection.context_size_tokens : options.context_size;
                const auto backend=selection.backend=="http" ? agent_inference_backend::http :
                    (selection.backend=="cli" ? agent_inference_backend::cli : agent_inference_backend::server_context);
                if (!initialize_agent_runtime_session_from_resident_model(inference_options,backend,
                        handle.model,session,failure)) return false;
            } else if (!initialize_agent_runtime_session(inference_options,agent_inference_backend::server_context,
                    false,"skill description",session,failure)) return false;
        }
        auto configured=request;configured.options.n_threads=options.n_threads;
        if (!session.active_inference_session()->capabilities.json_schema) configured.json_schema.clear();
        configured.options.generation_trace=options.generation_trace;
        auto * active=session.active_inference_session();
        if (!active->inference->generate(configured,result) || !common_agent_generation_succeeded(result)) {
            failure="skill description inference failed: "+result.error_message;return false;
        }
        return true;
    }

    daemon_options options;
    agent_resource_store & resources;
    std::shared_ptr<common_agent_runtime_model_residency> residency;
    common_agent_model_selection selection;
    common_agent_runtime_model_resident_handle handle;
    common_agent_runtime_session session;
};
} // namespace

agent_skill_describer make_agent_template_import_describer(const daemon_options & options,
        std::shared_ptr<common_agent_runtime_model_residency> residency, agent_resource_store & resources) {
    auto state = std::make_shared<import_inference_session>(options, std::move(residency), resources);
    return [state](common_agent_bootstrap_package & package, std::string & error) {
        return state->describe(package, error);
    };
}
