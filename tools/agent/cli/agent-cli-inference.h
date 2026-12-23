#pragma once

#include "agent/agent-inference.h"
#include "common.h"
#include "chat.h"
#include "llama.h"

#include <memory>
#include <vector>

struct server_context;

std::unique_ptr<common_agent_inference> make_llama_cli_agent_inference(
    llama_model * model,
    const common_chat_templates * templates,
    const std::vector<llama_adapter_lora *> & adapters = {},
    const std::vector<float> & adapter_scales = {},
    size_t context_size_tokens = 0);

std::unique_ptr<common_agent_inference> make_server_context_agent_inference(
    server_context & server,
    const common_params & params_base,
    const std::vector<llama_logit_bias> & logit_bias_eog,
    const common_chat_templates * templates,
    bool supports_image,
    bool supports_audio,
    const llama_vocab * vocab,
    size_t context_tokens,
    bool alc_enabled = false,
    std::shared_ptr<const common_learning_execution_identity> execution_identity = {});
