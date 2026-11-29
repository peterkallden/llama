#pragma once
// Local read-only adapter for existing graph eval callbacks, not a new core API.
// Requires non-fused attention, one token/stream, standard exclusive KV and F32
// softmax rows. Internal tensor names/layout are pinned to this source revision.
// Missing/fused/unsupported rows fail closed; no QK reconstruction is performed.
#include "llama-backend.h"
#include "llama-kv-cache.h"
#include "llama-model.h"
#include "experiment.h"
#include "ggml-backend.h"

namespace recirculation {
inline unsigned attention_kv_head(unsigned head,unsigned query_heads,unsigned kv_heads) {
    if (!kv_heads || !query_heads || query_heads%kv_heads || head>=query_heads) throw std::invalid_argument("invalid GQA head mapping");
    return head/(query_heads/kv_heads);
}
struct attention_observer {
    int layer = 16;
    bool enabled = false;
    bool captured = false;
    const char * error = nullptr;
    int64_t columns = 0, heads = 0;
    std::vector<float> weights;
    std::vector<llama_pos> focus;
    void begin() { captured=false;error=nullptr;weights.clear(); }
    static bool callback(ggml_tensor * tensor,bool ask,void * data) noexcept {
        auto & self=*static_cast<attention_observer *>(data);
        try {
            const bool wanted=self.enabled && std::string(tensor->name)=="kq_soft_max-"+std::to_string(self.layer);
            if (ask) return wanted;
            if (!wanted) return true;
            if (self.captured || tensor->type!=GGML_TYPE_F32 || tensor->ne[1]!=1 || tensor->ne[3]!=1 ||
                tensor->ne[0]<=0 || tensor->ne[0]>1024 || tensor->ne[2]<=0 || tensor->ne[2]>128 || !ggml_is_contiguous(tensor) || !tensor->buffer || !tensor->data) {
                self.error="unsupported attention row shape/type";return true;
            }
            self.columns=tensor->ne[0];self.heads=tensor->ne[2];
            self.weights.resize(size_t(self.columns*self.heads));
            ggml_backend_tensor_get(tensor,self.weights.data(),0,self.weights.size()*sizeof(float));
            self.captured=true;
        } catch (...) { self.error="attention callback failed"; }
        return true;
    }
    // Called only after synchronized decode; cache metadata maps physical rows
    // to logical positions. Empty/padded/future entries must have zero weight.
    experiment_json finish(llama_context * ctx,llama_pos query) const {
        if (!captured || error) throw std::runtime_error(error?error:"attention row unavailable (possibly fused)");
        auto * cache=dynamic_cast<llama_kv_cache *>(llama_get_memory(ctx));
        if (!cache || !cache->supports_rewind_last()) throw std::runtime_error("unsupported attention memory mapping");
        const auto & cells=cache->get_cells(0);
        const auto * model=llama_get_model(ctx);
        const auto nq=model->hparams.n_head(layer),nkv=model->hparams.n_head_kv(layer);
        if (heads!=nq) throw std::runtime_error("attention query-head dimension mismatch");
        experiment_json result=experiment_json::array();
        for (unsigned head=0;head<nq;++head) {
            double sum=0,entropy=0;experiment_json entries=experiment_json::array();
            std::vector<std::pair<float,llama_pos>> ranked;
            for (int64_t cell=0;cell<columns;++cell) {
                const float value=weights[size_t(head*columns+cell)];
                if (!std::isfinite(value) || value<0) throw std::runtime_error("invalid attention probability");
                sum+=value;
                const bool valid=size_t(cell)<cells.size() && !cells.is_empty(cell) && cells.seq_has(cell,0) && cells.pos_get(cell)<=query;
                if (!valid) { if (value>1e-7) throw std::runtime_error("unmapped/future attention mass");continue; }
                const auto position=cells.pos_get(cell);
                if (value>0) entropy-=value*std::log(value);
                ranked.push_back({value,position});
                if (focus.empty() || std::find(focus.begin(),focus.end(),position)!=focus.end())
                    entries.push_back({{"position",position},{"probability",value}});
            }
            if (std::abs(sum-1)>1e-4) throw std::runtime_error("attention row is not normalized");
            std::sort(ranked.begin(),ranked.end(),[](const auto & a,const auto & b){return a.first==b.first?a.second<b.second:a.first>b.first;});
            experiment_json top=experiment_json::array();
            for (size_t i=0;i<std::min<size_t>(3,ranked.size());++i) top.push_back({{"position",ranked[i].second},{"probability",ranked[i].first}});
            result.push_back({{"entropy",entropy},{"top",top},{"query_head",head},{"kv_head",attention_kv_head(head,nq,nkv)},{"entries",entries}});
        }
        return {{"layer",layer},{"query_position",query},{"heads",result}};
    }
};
}
