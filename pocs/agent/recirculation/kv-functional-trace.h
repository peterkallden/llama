#pragma once

// Local mechanism diagnostic built on the model-neutral logical KV API.
// Each branch restores an isolated checkpoint immediately after the treated
// token, before decoding any suffix. Pass A logits remain the first readout.
// No function labels, trigger policies or learning authority are inferred here.
#include "historical-window.h"
#include "llama-kv-access.h"
#include <array>

namespace recirculation {
// Turn a failed generic access operation into a failed experiment, never fallback.
inline void kv_require(llama_kv_status status) {
    if (status!=llama_kv_status::success) throw std::runtime_error(std::string("logical KV access: ")+llama_kv_status_name(status));
}
// Observe cache-native changes only; cosine/norm changes imply no function label.
inline experiment_json kv_vector_change(const llama_kv_snapshot_ptr & baseline,const llama_kv_snapshot_ptr & treated,llama_kv_component part) {
    std::vector<float> a,b;kv_require(llama_kv_snapshot_values(baseline,part,a));kv_require(llama_kv_snapshot_values(treated,part,b));
    if (a.size()!=b.size()) throw std::runtime_error("KV observation size changed");
    double aa=0,bb=0,delta=0,dot=0;
    for (size_t i=0;i<a.size();++i) {
        if (!std::isfinite(a[i]) || !std::isfinite(b[i])) throw std::runtime_error("non-finite KV observation");
        aa+=double(a[i])*a[i];bb+=double(b[i])*b[i];dot+=double(a[i])*b[i];
        delta+=(double(a[i])-b[i])*(double(a[i])-b[i]);
    }
    return {{"elements",a.size()},{"delta_norm",std::sqrt(delta)},
        {"relative_delta",aa>1e-20?experiment_json(std::sqrt(delta/aa)):experiment_json(nullptr)},
        {"cosine",aa>1e-20 && bb>1e-20?experiment_json(dot/std::sqrt(aa*bb)):experiment_json(nullptr)}};
}
// Run the frozen arms from identical token prefixes. All cache edits precede
// suffix decode; each branch owns a fresh context and retains Pass A readout.
inline void kv_functional_trace(llama_model * model,const std::vector<experiment_case> & cases,
        recirculation_config config,std::ostream & trace) {
    if (config.alpha!=0.03f || config.beta!=1) throw std::invalid_argument("KV functional trace fixes alpha=.03 beta=1");
    const std::array<uint32_t,3> layers{{6,12,16}};
    for (const auto & item:cases) {
        if (item.task_type!="object_location") continue;
        const size_t target=size_t(item.target_position);
        if (item.target_position<0 || target+1>=item.prompt_tokens.size()) throw std::runtime_error("invalid KV functional anchor");
        for (auto pair:{std::pair<size_t,size_t>{7,2},{11,4}}) {
            const auto started=std::chrono::steady_clock::now();
            config.source_layer_input=pair.first;config.destination_layer_input=pair.second;
            llama_backend baseline(model,config,640);
            capture original;
            for (size_t i=0;i<target;++i) {
                if (!baseline.first(item.prompt_tokens[i],int32_t(i),false,original)) throw std::runtime_error("KV prefix decode failed");
            }
            const auto prefix=window_state(baseline.context());
            if (!baseline.first(item.prompt_tokens[target],int32_t(target),true,original)) throw std::runtime_error("KV baseline token failed");
            baseline.clear_hooks();
            std::array<llama_kv_snapshot_ptr,3> base_kv,full_kv;
            for (size_t i=0;i<layers.size();++i) kv_require(llama_kv_capture(baseline.context(),{layers[i],0,int32_t(target),llama_kv_component::both},base_kv[i]));
            window_result states;states.baseline_logits=original.logits;
            states.baseline_sequence_state=window_sequence_state(baseline.context());
            std::vector<float> patch;float sn=0,dn=0;
            if (!recirculation_mix(original.destination.data(),original.source.data(),original.source.size(),config.alpha,1,patch,sn,dn))
                throw std::runtime_error("KV recirculation mix failed");
            llama_backend full(model,config,640);window_restore(full.context(),prefix);
            bool matched=false;
            if (!full.second(item.prompt_tokens[target],int32_t(target),patch,matched) || !matched)
                throw std::runtime_error("KV recirculation token failed");
            full.clear_hooks();
            for (size_t i=0;i<layers.size();++i) kv_require(llama_kv_capture(full.context(),{layers[i],0,int32_t(target),llama_kv_component::both},full_kv[i]));
            const auto checkpoint=window_state(full.context());
            states.refined_sequence_state=window_sequence_state(full.context());
            const auto score=[&](const window_result & state,bool refined) {
                const auto expected=historical_window_continuation_score(model,item,item.expected,config,state,target+1,refined);
                const auto incorrect=historical_window_continuation_score(model,item,item.incorrect,config,state,target+1,refined);
                return experiment_json{{"margin",expected.total-incorrect.total},{"expected_logprobs",expected.token_logprobs},{"incorrect_logprobs",incorrect.token_logprobs}};
            };
            const auto base_score=score(states,false),full_score=score(states,true);
            const double gain=full_score.at("margin").get<double>()-base_score.at("margin").get<double>();
            for (size_t i=0;i<layers.size();++i) {
                experiment_json arms=experiment_json::array();
                for (unsigned arm=0;arm<4;++arm) {
                    const auto part=arm==0?llama_kv_component::key:arm==1?llama_kv_component::value:llama_kv_component::both;
                    llama_backend trial(model,config,640);window_restore(trial.context(),checkpoint);
                    if (!trial.ready(int32_t(target+1))) throw std::runtime_error("suffix already present before KV restore");
                    kv_require(llama_kv_restore(trial.context(),arm==3?full_kv[i]:base_kv[i],part));
                    if (!trial.ready(int32_t(target+1))) throw std::runtime_error("KV restore changed logical sequence metadata");
                    llama_kv_snapshot_ptr actual;kv_require(llama_kv_capture(trial.context(),{layers[i],0,int32_t(target),llama_kv_component::both},actual));
                    for (auto component:{llama_kv_component::key,llama_kv_component::value}) {
                        const bool restored=(uint8_t(part)&uint8_t(component)) && arm!=3;
                        std::vector<float> expected,observed;
                        kv_require(llama_kv_snapshot_values(restored?base_kv[i]:full_kv[i],component,expected));
                        kv_require(llama_kv_snapshot_values(actual,component,observed));
                        if (expected!=observed) throw std::runtime_error("KV restore changed wrong values");
                    }
                    auto state=states;state.refined_sequence_state=window_sequence_state(trial.context());
                    const auto candidate=score(state,true);
                    if (arm==3) for (const std::string branch:{"expected_logprobs","incorrect_logprobs"}) {
                        const auto a=full_score.at(branch).get<std::vector<double>>(),b=candidate.at(branch).get<std::vector<double>>();
                        if (a.size()!=b.size()) throw std::runtime_error("KV identity continuation size changed");
                        for (size_t j=0;j<a.size();++j) if (std::abs(a[j]-b[j])>1e-4) throw std::runtime_error("KV identity continuation differs");
                    }
                    const double removed=full_score.at("margin").get<double>()-candidate.at("margin").get<double>();
                    arms.push_back({{"arm",arm==0?"restore_k":arm==1?"restore_v":arm==2?"restore_both":"identity"},
                        {"score",candidate},{"removed_margin_effect",removed},
                        {"removed_fraction",std::abs(gain)>1e-4?experiment_json(removed/gain):experiment_json(nullptr)}});
                }
                const auto metadata=llama_kv_snapshot_metadata(base_kv[i]);
                trace << experiment_json{{"event","kv_functional_trace"},{"case_id",item.id},{"source",pair.first},{"destination",pair.second},
                    {"cache_layer",layers[i]},{"position",target},{"first_suffix_position",target+1},{"kv_heads",metadata.heads},
                    {"key_head_dim",metadata.key_head_dim},{"value_head_dim",metadata.value_head_dim},
                    {"baseline",base_score},{"full",full_score},{"recirculation_gain",gain},
                    {"key_change",kv_vector_change(base_kv[i],full_kv[i],llama_kv_component::key)},
                    {"value_change",kv_vector_change(base_kv[i],full_kv[i],llama_kv_component::value)},
                    {"arms",arms},{"restored_before_suffix",true},{"identity_checked",true},
                    {"elapsed_pair_wall_us",std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count()}}
                    .dump() << std::endl;
            }
        }
    }
}
}
