#pragma once
#include "historical-window.h"
#include <random>

namespace recirculation {
inline std::vector<float> transfer_control(size_t width) {
    std::mt19937 random(20261129);
    std::vector<float> values(width);
    for (float & value : values) value = float(int(random()%2001)-1000)/1000;
    return values;
}
inline void transfer_map(llama_model * model, const std::vector<experiment_case> & cases,
        recirculation_config config, std::ostream & trace) {
    if (config.alpha != 0.03f || config.beta != 1 || llama_model_n_layer(model)<=16)
        throw std::invalid_argument("transfer map requires alpha=.03 beta=1 and observation layer 16");
    for (const auto & item : cases) {
        if (item.task_type != "object_location") continue;
        for (size_t source : {7u,11u,14u}) for (size_t destination : {2u,4u,6u}) {
            config.source_layer_input=source;config.destination_layer_input=destination;
            for (const std::string anchor : {"update_end","answer"}) {
                const auto started=std::chrono::steady_clock::now();
                const size_t target=anchor=="update_end" ? size_t(item.target_position) : item.prompt_tokens.size()-2;
                if (target<2 || target+1>=item.prompt_tokens.size()) throw std::runtime_error("invalid transfer anchor");
                const size_t start=target-2, end=start+4;
                std::vector<llama_token> prefix(item.prompt_tokens.begin(),item.prompt_tokens.begin()+start);
                std::vector<llama_token> window(item.prompt_tokens.begin()+start,item.prompt_tokens.begin()+end);
                window_patch_options options;options.observation_layer=16;
                const auto direct=run_window(model,config,prefix,window,2,1,0.5f,window_target_mode::fixed,0,0,1,1,1,false,options);
                auto identity_config=config;identity_config.alpha=0;
                const auto identity=run_window(model,identity_config,prefix,window,2,1,0.5f,window_target_mode::fixed,0,0,1,1,1,false,options);
                options.initial_direction=transfer_control(llama_model_n_embd(model));
                const auto control=run_window(model,config,prefix,window,2,1,0.5f,window_target_mode::fixed,0,0,1,1,1,false,options);
                const auto score=[&](const window_result & result,bool refined) {
                    const auto expected=historical_window_continuation_score(model,item,item.expected,config,result,end,refined);
                    const auto incorrect=historical_window_continuation_score(model,item,item.incorrect,config,result,end,refined);
                    return experiment_json{{"margin",expected.total-incorrect.total},{"expected_logprobs",expected.token_logprobs},
                        {"incorrect_logprobs",incorrect.token_logprobs},{"patch_norm",refined?result.patch_displacement_norms.front():0},
                        {"relative_patch_norm",refined?result.patch_displacement_norms.front()/result.original_destination_norm:0},
                        {"observation_change_norm",refined?result.observation_change_norm:std::optional<double>(0)},
                        {"replay_wall_us",result.replay_wall_us}};
                };
                const auto baseline=score(direct,false),treated=score(direct,true),noop=score(identity,true),noise=score(control,true);
                for (const std::string branch : {"expected_logprobs","incorrect_logprobs"}) {
                    const auto a=baseline.at(branch).get<std::vector<double>>(),b=noop.at(branch).get<std::vector<double>>();
                    if (a.size()!=b.size()) throw std::runtime_error("identity continuation size changed");
                    for (size_t i=0;i<a.size();++i) if (std::abs(a[i]-b[i])>1e-4)
                        throw std::runtime_error("identity continuation differs");
                }
                if (identity.patch_displacement_norms.front()!=0 || std::abs(direct.patch_displacement_norms.front()-control.patch_displacement_norms.front())>1e-4)
                    throw std::runtime_error("transfer control norm mismatch");
                trace << experiment_json{{"event","transfer_map"},{"case_id",item.id},{"source",source},{"destination",destination},
                    {"anchor",anchor},{"position",target},{"window_end",end},{"observation_layer",16},{"baseline",baseline},
                    {"direct",treated},{"identity",noop},{"control",noise},{"control_seed",20261129},
                    {"identity_checked",true},{"norm_matched",true},
                    {"total_wall_us",std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count()}}.dump() << std::endl;
            }
        }
    }
}
}
