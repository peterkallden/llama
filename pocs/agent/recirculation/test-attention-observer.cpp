// Contract checks for the local observer: unsupported captures fail closed and
// grouped query heads map to the actual shared KV head, never modulo indexing.
#include "attention-study.h"
#include <cassert>
int main() {
    using namespace recirculation;
    assert(attention_pairs(false,attention_profile::oracle_opportunity)==(std::vector<std::pair<size_t,size_t>>{{7,2},{11,4}}));
    assert(attention_anchors(false,attention_profile::oracle_opportunity)==(std::vector<std::string>{"write","read"}));
    assert(attention_anchors(false,attention_profile::full_map)==(std::vector<std::string>{"write","read","late"}));
    assert(attention_anchors(false,attention_profile::fixed_write)==(std::vector<std::string>{"write"}));
    for (const size_t limit:{size_t(0),size_t(257)}) {
        bool rejected=false;
        try { read_experiment_cases(nullptr,"unused",limit); }
        catch (const std::invalid_argument &) { rejected=true; }
        assert(rejected);
    }
    recirculation_config config;
    config.alpha=.5f;
    std::ostringstream trace;
    bool invalid_config=false;
    try { attention_study(nullptr,{},experiment_json::object(),config,trace); }
    catch (const std::invalid_argument &) { invalid_config=true; }
    assert(invalid_config);
    assert(attention_kv_head(0,16,8)==0);
    assert(attention_kv_head(1,16,8)==0);
    assert(attention_kv_head(15,16,8)==7);
    for (auto dimensions : {std::array<unsigned,3>{0,0,8}, {16,16,8}, {0,15,8}, {0,16,0}}) {
        bool rejected=false;
        try { attention_kv_head(dimensions[0],dimensions[1],dimensions[2]); }
        catch (const std::invalid_argument &) { rejected=true; }
        assert(rejected);
    }
    attention_observer observer;
    ggml_tensor tensor{};
    ggml_set_name(&tensor,"kq_soft_max-16");
    assert(!attention_observer::callback(&tensor,true,&observer));
    observer.enabled=true;
    assert(attention_observer::callback(&tensor,true,&observer));
    tensor.type=GGML_TYPE_F16; // Must reject before attempting a backend read.
    attention_observer::callback(&tensor,false,&observer);
    assert(observer.error && !observer.captured);
    observer.begin();
    tensor.type=GGML_TYPE_F32;
    tensor.ne[0]=tensor.ne[1]=tensor.ne[2]=tensor.ne[3]=1;
    tensor.nb[0]=tensor.nb[1]=tensor.nb[2]=tensor.nb[3]=sizeof(float);
    attention_observer::callback(&tensor,false,&observer);
    assert(observer.error && !observer.captured); // Unallocated valid-shape tensors also fail closed.
    observer.begin();
    assert(!observer.error && !observer.captured && observer.weights.empty());
    bool rejected=false;
    try { observer.finish(nullptr,0); }
    catch (const std::runtime_error &) { rejected=true; }
    assert(rejected);
    ggml_set_name(&tensor,"flash_attn_ext-16");
    assert(!attention_observer::callback(&tensor,true,&observer));
}
