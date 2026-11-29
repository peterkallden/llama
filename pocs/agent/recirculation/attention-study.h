#pragma once
// Frozen local read/write opportunity study. All arms use non-fused attention.
// Observation uses actual softmax rows, not a reimplementation of QK math.
#include "attention-observer.h"
#include "window.h"
#include "llama-kv-access.h"
#include "transfer-map.h"

namespace recirculation {
inline size_t attention_token(llama_model * model,const experiment_case & item,size_t start,size_t length) {
    std::string text;const auto lengths=experiment_token_byte_lengths(model,item.prompt_tokens,text);
    size_t token=0;
    if (text!=item.prompt || !recirculation_token_for_span(lengths,start,length,token)) throw std::runtime_error("invalid attention token anchor");
    return token;
}
struct attention_anchor_set { size_t old_position,question_start,entity_position,read,write,late; };

inline attention_anchor_set resolve_attention_anchors(llama_model * model,const experiment_case & item,
        const experiment_json & spec,bool question_start_rule=false) {
    if (item.prompt_tokens.size()<2) throw std::invalid_argument("attention prompt too short");
    const auto question=spec.at("question_text").get<std::string>(),entity=spec.at("entity_text").get<std::string>();
    if (question.empty() || entity.empty()) throw std::invalid_argument("empty attention anchor span");
    const size_t qbyte=item.prompt.find(question);
    if (qbyte==std::string::npos || item.prompt.find(question,qbyte+question.size())!=std::string::npos) throw std::runtime_error("ambiguous question span");
    const size_t ebyte=item.prompt.find(entity,qbyte);
    if (ebyte==std::string::npos || ebyte+entity.size()>qbyte+question.size()) throw std::runtime_error("query entity missing");
    if (item.prompt.find(entity,ebyte+entity.size())<qbyte+question.size()) throw std::runtime_error("ambiguous query entity");
    const auto old_span=spec.at("old_state_text").get<std::string>();
    const size_t old_byte=item.prompt.find(old_span);
    if (old_byte==std::string::npos || item.prompt.find(old_span,old_byte+old_span.size())!=std::string::npos) throw std::runtime_error("ambiguous old-state span");
    const size_t old_position=attention_token(model,item,old_byte,old_span.size());
    const size_t question_start=attention_token(model,item,qbyte,1);
    const size_t entity_position=attention_token(model,item,ebyte,entity.size());
    const size_t read=question_start_rule?question_start:entity_position;
    const size_t write=size_t(item.target_position),late=item.prompt_tokens.size()-2;
    if (!(write<question_start && question_start<=read && read<late)) throw std::runtime_error("invalid ordered attention anchors");
    return {old_position,question_start,entity_position,read,write,late};
}

// Tokenization-only preflight shares all anchor rules with real execution.
inline void attention_preflight(llama_model * model,const std::vector<experiment_case> & cases,
        const experiment_json & specs,std::ostream & trace) {
    for (const auto & item:cases) {
        if (item.task_type!="object_location") continue;
        const auto anchors=resolve_attention_anchors(model,item,specs.at(item.id));
        for (const auto & answer:{item.expected,item.incorrect}) {
            const auto tokens=experiment_tokenize(model,item.prompt+answer);
            if (tokens.size()<=item.prompt_tokens.size() || tokens.size()>640 ||
                    !std::equal(item.prompt_tokens.begin(),item.prompt_tokens.end(),tokens.begin()))
                throw std::runtime_error("invalid oracle continuation token prefix/budget");
        }
        trace << experiment_json{{"event","oracle_preflight"},{"case_id",item.id},{"prompt_tokens",item.prompt_tokens.size()},
            {"write_position",anchors.write},{"read_position",anchors.read},{"inference",false}}.dump()<<std::endl;
    }
}

enum class attention_profile { full_map, fixed_write, oracle_opportunity };

inline std::vector<std::pair<size_t,size_t>> attention_pairs(bool observe_only,attention_profile profile) {
    return observe_only || profile==attention_profile::fixed_write ?
        std::vector<std::pair<size_t,size_t>>{{7,2}} : std::vector<std::pair<size_t,size_t>>{{7,2},{11,4}};
}
inline std::vector<std::string> attention_anchors(bool observe_only,attention_profile profile) {
    if (observe_only || profile==attention_profile::fixed_write) return {"write"};
    if (profile==attention_profile::oracle_opportunity) return {"write","read"};
    return {"write","read","late"};
}

inline void attention_study(llama_model * model,const std::vector<experiment_case> & cases,
        const experiment_json & specs,recirculation_config config,std::ostream & trace,bool observe_only=false,bool question_start_rule=false,attention_profile profile=attention_profile::full_map) {
    if (config.alpha!=.03f || config.beta!=1 || llama_model_n_layer(model)<=16)
        throw std::invalid_argument("attention study requires alpha=.03 beta=1 and attention layer 16");
    for (const auto & item:cases) {
        if (item.task_type!="object_location") continue;
        if (item.prompt_tokens.size()<2) throw std::invalid_argument("attention prompt too short");
        std::string rendered;
        const auto lengths=experiment_token_byte_lengths(model,item.prompt_tokens,rendered);
        trace << experiment_json{{"event","attention_tokens"},{"case_id",item.id},{"prompt",rendered},
            {"token_ids",item.prompt_tokens},{"token_byte_lengths",lengths}}.dump()<<std::endl;
        const auto [old_position,question_start,entity_position,read,write,late]=
            resolve_attention_anchors(model,item,specs.at(item.id),question_start_rule);
        const auto pairs=attention_pairs(observe_only,profile);
        for (auto pair:pairs) {
            config.source_layer_input=pair.first;config.destination_layer_input=pair.second;config.alpha=.03f;config.beta=1;
            const auto anchors=attention_anchors(observe_only,profile);
            for (const std::string & anchor:anchors) {
                const auto started=std::chrono::steady_clock::now();
                const size_t target=anchor=="write"?write:anchor=="read"?read:late;
                attention_observer observer;observer.focus={int32_t(old_position),int32_t(write),int32_t(entity_position),int32_t(late)};
                llama_backend base(model,config,640,1,1,1,attention_observer::callback,&observer,true);
                capture original;
                experiment_json prefix_reads=experiment_json::array();
                for (size_t i=0;i<target;++i) {
                    observer.enabled=i>=question_start;observer.begin();
                    if (!base.first(item.prompt_tokens[i],int32_t(i),false,original)) throw std::runtime_error("attention prefix failed");
                    if (observer.enabled) {auto row=observer.finish(base.context(),i);row["pass"]="A";prefix_reads.push_back(row);}
                }
                const auto prefix=window_state(base.context());
                observer.enabled=target>=question_start;observer.begin();
                if (!base.first(item.prompt_tokens[target],int32_t(target),true,original)) throw std::runtime_error("attention baseline target failed");
                if (observer.enabled) {auto row=observer.finish(base.context(),target);row["pass"]="A";prefix_reads.push_back(row);}
                base.clear_hooks();
                llama_kv_snapshot_ptr baseline_kv;
                if (llama_kv_capture(base.context(),{16,0,int32_t(target),llama_kv_component::both},baseline_kv)!=llama_kv_status::success)
                    throw std::runtime_error("attention baseline KV capture failed");
                const auto after_a=window_state(base.context());
                experiment_json arms=experiment_json::array();
                std::vector<std::string> arm_names={"baseline"};
                if (!observe_only) arm_names={"baseline","identity","control","recirculation"};
                if (!observe_only && anchor=="write" && profile!=attention_profile::oracle_opportunity) arm_names.insert(arm_names.end(),{"restore_k","restore_v","restore_both"});
                for (const std::string & arm:arm_names) {
                    attention_observer observation;observation.focus=observer.focus;
                    llama_backend trial(model,config,640,1,1,1,attention_observer::callback,&observation,true);
                    experiment_json reads=prefix_reads;
                    capture current;
                    std::vector<float> logits=original.logits;
                    double patch_norm=0;
                    if (arm=="baseline") window_restore(trial.context(),after_a);
                    else {
                        window_restore(trial.context(),prefix);
                        std::vector<float> patch;float sn=0,dn=0;
                        auto source=arm=="control"?transfer_control(original.source.size()):original.source;
                        const float alpha=arm=="identity"?0:.03f;
                        if (!recirculation_mix(original.destination.data(),source.data(),source.size(),alpha,1,patch,sn,dn)) throw std::runtime_error("attention mix failed");
                        patch_norm=window_patch_displacement_norm(patch,original.destination);
                        bool matched=false;observation.enabled=target>=question_start;observation.begin();
                        if (!trial.second(item.prompt_tokens[target],int32_t(target),patch,matched) || !matched) throw std::runtime_error("attention B failed");
                        if (observation.enabled) {auto row=observation.finish(trial.context(),target);row["pass"]="B";reads.push_back(row);}
                        trial.clear_hooks();
                        if (arm.rfind("restore_",0)==0) {
                            auto component=arm=="restore_k"?llama_kv_component::key:arm=="restore_v"?llama_kv_component::value:llama_kv_component::both;
                            if (!trial.ready(target+1) || llama_kv_restore(trial.context(),baseline_kv,component)!=llama_kv_status::success || !trial.ready(target+1))
                                throw std::runtime_error("attention KV restore failed");
                        }
                    }
                    for (size_t i=target+1;i<item.prompt_tokens.size();++i) {
                        observation.enabled=i>=question_start;observation.begin();
                        if (!trial.first(item.prompt_tokens[i],int32_t(i),false,current)) throw std::runtime_error("attention suffix failed");
                        logits=std::move(current.logits);
                        if (observation.enabled) {auto row=observation.finish(trial.context(),i);row["pass"]="A";reads.push_back(row);}
                        trial.clear_hooks();
                    }
                    const auto state=window_sequence_state(trial.context());
                    const auto score=[&](const std::string & answer,const std::vector<uint8_t> & saved,const std::vector<float> & readout) {
                        const auto tokens=experiment_tokenize(model,item.prompt+answer);
                        if (tokens.size()<=item.prompt_tokens.size() || !std::equal(item.prompt_tokens.begin(),item.prompt_tokens.end(),tokens.begin())) throw std::runtime_error("attention continuation prefix mismatch");
                        llama_backend host(model,config,640,1,1,1,nullptr,nullptr,true);
                        if (llama_state_seq_set_data(host.context(),saved.data(),saved.size(),0)!=saved.size()) throw std::runtime_error("attention state import failed");
                        auto next=readout;std::vector<double> values;
                        for (size_t p=item.prompt_tokens.size();p<tokens.size();++p) {
                            values.push_back(recirculation_token_log_probability(next,tokens[p]));
                            if (p+1<tokens.size()) {capture c;if(!host.first(tokens[p],int32_t(p),false,c)) throw std::runtime_error("attention continuation failed");next=std::move(c.logits);}
                        }
                        return values;
                    };
                    const auto expected=score(item.expected,state,logits),incorrect=score(item.incorrect,state,logits);
                    if (arm=="baseline") {
                        llama_backend plain(model,config,640,1,1,1,nullptr,nullptr,true);capture last;
                        for (size_t p=0;p<item.prompt_tokens.size();++p) {
                            if(!plain.first(item.prompt_tokens[p],int32_t(p),p==target,last)) throw std::runtime_error("unobserved baseline failed");
                            plain.clear_hooks();
                        }
                        const auto plain_state=window_sequence_state(plain.context());
                        const auto a=score(item.expected,plain_state,last.logits),b=score(item.incorrect,plain_state,last.logits);
                        for (const auto & values:{std::pair<std::vector<double>,std::vector<double>>{expected,a},{incorrect,b}}) {
                            if(values.first.size()!=values.second.size()) throw std::runtime_error("observer neutrality shape differs");
                            for(size_t j=0;j<values.first.size();++j) if(std::abs(values.first[j]-values.second[j])>1e-4) throw std::runtime_error("observer changes baseline scores");
                        }
                    }
                    const double margin=std::accumulate(expected.begin(),expected.end(),0.)-std::accumulate(incorrect.begin(),incorrect.end(),0.);
                    arms.push_back({{"arm",arm},{"margin",margin},{"expected_logprobs",expected},{"incorrect_logprobs",incorrect},{"patch_norm",patch_norm},{"attention",reads}});
                }
                if (!observe_only) {
                const auto & baseline=arms[0];const auto & identity=arms[1];
                for (const std::string branch:{"expected_logprobs","incorrect_logprobs"}) {
                    const auto a=baseline.at(branch).get<std::vector<double>>(),b=identity.at(branch).get<std::vector<double>>();
                    if (a.size()!=b.size()) throw std::runtime_error("attention identity shape mismatch");
                    for(size_t i=0;i<a.size();++i) if(std::abs(a[i]-b[i])>1e-4) throw std::runtime_error("attention identity differs");
                }
                if (std::abs(arms[2]["patch_norm"].get<double>()-arms[3]["patch_norm"].get<double>())>1e-4) throw std::runtime_error("attention control norm differs");
                }
                trace << experiment_json{{"event","attention_study"},{"phase",observe_only?"observe":"evaluate"},{"case_id",item.id},{"source",pair.first},{"destination",pair.second},{"anchor",anchor},
                    {"position",target},{"old_position",old_position},{"write_position",write},{"entity_position",entity_position},{"read_position",read},{"question_start",question_start},{"late_position",late},
                    {"flash_attention",false},{"observation_checked",true},{"identity_checked",!observe_only},{"norm_matched",!observe_only},{"arms",arms},
                    {"wall_us",std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count()}}.dump()<<std::endl;
            }
        }
    }
}
}
