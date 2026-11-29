#include "llama-kv-access.h"
#include "llama-kv-cache.h"
#include "llama-kv-cache-iswa.h"
#include "llama-model.h"
#include "llama-ext.h"
#include "ggml-backend.h"
#include "llama-io.h"
#include <cstring>
#include <numeric>

struct state_buffer : llama_io_write_i, llama_io_read_i {
    std::vector<uint8_t> data;
    size_t offset=0;
    bool reading=false;
    void write(const void * src,size_t size) override {
        const auto * bytes=static_cast<const uint8_t *>(src);data.insert(data.end(),bytes,bytes+size);
    }
    void write_tensor(ggml_tensor * tensor,size_t start,size_t size) override {
        std::vector<uint8_t> bytes(size);ggml_backend_tensor_get(tensor,bytes.data(),start,size);write(bytes.data(),size);
    }
    void read(void * dst,size_t size) override {
        reading=true;
        GGML_ASSERT(offset<=data.size() && size<=data.size()-offset);std::memcpy(dst,data.data()+offset,size);offset+=size;
    }
    void read_tensor(ggml_tensor * tensor,size_t start,size_t size) override {
        std::vector<uint8_t> bytes(size);read(bytes.data(),size);ggml_backend_tensor_set(tensor,bytes.data(),start,size);
    }
    size_t n_bytes() override {return reading?offset:data.size();}
};

static std::vector<uint8_t> bytes(ggml_tensor * t) {
    std::vector<uint8_t> result(ggml_nbytes(t));
    ggml_backend_tensor_get(t,result.data(),0,result.size());
    return result;
}
static void fill(llama_kv_cache & cache,float offset) {
    for (auto * tensor:llama_memory_get_tensors(&cache)) {
        std::vector<uint8_t> data(ggml_nbytes(tensor));
        const size_t unit=ggml_type_size(tensor->type);
        for (size_t i=0;i<data.size()/unit;++i) {
            const float value=offset+float(i%64);
            if (unit==4) std::memcpy(data.data()+i*unit,&value,unit);
            else {auto half=ggml_fp32_to_fp16(value);std::memcpy(data.data()+i*unit,&half,unit);}
        }
        ggml_backend_tensor_set(tensor,data.data(),0,data.size());
    }
}
static void mark(llama_kv_cache & cache,uint32_t cell,llama_pos position) {
    auto & cells=const_cast<llama_kv_cells &>(cache.get_cells(0));
    cells.pos_set(cell,position);cells.seq_add(cell,0);
}
int main() {
    llama_backend_init();
    std::unique_ptr<llama_model> model(llama_model_create(LLM_ARCH_QWEN3,llama_model_default_params()));
    model->hparams={};auto & h=model->hparams;
    h.n_layer_all=3;h.n_embd_head_k_full=4;h.n_embd_head_v_full=4;
    h.n_head_arr.fill(4);h.n_head_kv_arr.fill(2);
    std::iota(h.kv_source_impl.begin(),h.kv_source_impl.end(),0);
    model->layers.resize(3);
    for (auto type:{GGML_TYPE_F16,GGML_TYPE_F32}) for (bool transposed:{false,true}) {
        auto make=[&](unsigned sequences=1,unsigned swa=0,const llama_memory_i::layer_reuse_cb & reuse={}) {
            return std::make_unique<llama_kv_cache>(*model,false,h,type,type,transposed,false,true,16,sequences,swa,
                swa?LLAMA_SWA_TYPE_STANDARD:LLAMA_SWA_TYPE_NONE,nullptr,
                [](int32_t layer){return layer>0;},reuse,llama_memory_i::layer_share_cb{});
        };
        auto source=make(),target=make();
        mark(*source,0,5);mark(*source,1,9);mark(*target,3,5);mark(*target,4,9);
        fill(*source,1);fill(*target,100);
        llama_kv_selection selection;selection.layer=1;selection.position=5;
        llama_kv_snapshot_ptr original;
        GGML_ASSERT(source->kv_access()->kv_capture(selection,original)==llama_kv_status::success);
        const auto meta=llama_kv_snapshot_metadata(original);
        GGML_ASSERT(meta.heads==2 && meta.key_head_dim==4 && meta.selection.layer==1);
        std::vector<float> expected_key,expected_value;
        GGML_ASSERT(llama_kv_snapshot_values(original,llama_kv_component::key,expected_key)==llama_kv_status::success);
        GGML_ASSERT(llama_kv_snapshot_values(original,llama_kv_component::value,expected_value)==llama_kv_status::success);
        std::vector<std::pair<ggml_tensor *,std::vector<uint8_t>>> before;
        for (auto * tensor:llama_memory_get_tensors(target.get())) before.push_back({tensor,bytes(tensor)});
        GGML_ASSERT(target->kv_access()->kv_restore(*original,llama_kv_component::key)==llama_kv_status::success);
        llama_kv_snapshot_ptr restored;
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::success);
        std::vector<float> actual;
        llama_kv_snapshot_values(restored,llama_kv_component::key,actual);GGML_ASSERT(actual==expected_key);
        llama_kv_snapshot_values(restored,llama_kv_component::value,actual);GGML_ASSERT(actual!=expected_value);
        for (const auto & item:before) {
            const auto after=bytes(item.first);
            if (std::strstr(item.first->name,"k_l1")) {
                const size_t unit=ggml_type_size(type),start=3*8*unit;
                for (size_t i=0;i<after.size();++i) if (i<start || i>=start+8*unit) GGML_ASSERT(after[i]==item.second[i]);
            } else GGML_ASSERT(after==item.second);
        }
        std::vector<std::pair<ggml_tensor *,std::vector<uint8_t>>> before_value_restore;
        for (const auto & item:before) before_value_restore.push_back({item.first,bytes(item.first)});
        GGML_ASSERT(target->kv_access()->kv_restore(*original,llama_kv_component::value)==llama_kv_status::success);
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::success);
        llama_kv_snapshot_values(restored,llama_kv_component::value,actual);GGML_ASSERT(actual==expected_value);
        for (const auto & item:before_value_restore) {
            const auto after=bytes(item.first);
            for (size_t i=0;i<after.size();++i) {
                bool selected=false;
                if (std::strstr(item.first->name,"v_l1")) {
                    const size_t unit=ggml_type_size(type);
                    for (size_t j=0;j<8;++j) {
                        const size_t offset=(transposed?j*16+3:3*8+j)*unit;
                        selected=selected || (i>=offset && i<offset+unit);
                    }
                }
                if (!selected) GGML_ASSERT(after[i]==item.second[i]);
            }
        }
        const auto unchanged=bytes(before[0].first);
        GGML_ASSERT(target->kv_access()->kv_restore(*original,llama_kv_component::both)==llama_kv_status::success);
        GGML_ASSERT(bytes(before[0].first)==unchanged);
        GGML_ASSERT(target->get_cells(0).pos_get(3)==5 && target->get_cells(0).pos_get(4)==9);
        state_buffer serialized;
        source->state_write(serialized,0);
        target->state_read(serialized,0);
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::success);
        llama_kv_snapshot_values(restored,llama_kv_component::key,actual);GGML_ASSERT(actual==expected_key);
        fill(*target,100);
        GGML_ASSERT(target->kv_access()->kv_restore(*original,llama_kv_component::both)==llama_kv_status::success);
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::success);
        llama_kv_snapshot_values(restored,llama_kv_component::value,actual);GGML_ASSERT(actual==expected_value);
        {
            const auto other_type=type==GGML_TYPE_F16?GGML_TYPE_F32:GGML_TYPE_F16;
            llama_kv_cache incompatible(*model,false,h,other_type,other_type,transposed,false,true,16,1,0,
                LLAMA_SWA_TYPE_NONE,nullptr,[](int32_t layer){return layer>0;},nullptr,nullptr);
            mark(incompatible,0,5);fill(incompatible,200);
            const auto tensors=llama_memory_get_tensors(&incompatible);
            std::vector<std::vector<uint8_t>> preserved;
            for (auto * tensor:tensors) preserved.push_back(bytes(tensor));
            GGML_ASSERT(incompatible.kv_access()->kv_restore(*original,llama_kv_component::both)==llama_kv_status::incompatible_snapshot);
            for (size_t i=0;i<tensors.size();++i) GGML_ASSERT(bytes(tensors[i])==preserved[i]);
        }
        {
            llama_kv_cache alternate(*model,false,h,type,type,!transposed,false,true,16,1,0,
                LLAMA_SWA_TYPE_NONE,nullptr,[](int32_t layer){return layer>0;},nullptr,nullptr);
            mark(alternate,2,5);fill(alternate,300);
            GGML_ASSERT(alternate.kv_access()->kv_restore(*original,llama_kv_component::both)==llama_kv_status::success);
            GGML_ASSERT(alternate.kv_access()->kv_capture(selection,restored)==llama_kv_status::success);
            llama_kv_snapshot_values(restored,llama_kv_component::value,actual);GGML_ASSERT(actual==expected_value);
        }
        selection.position=6;
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::position_missing && !restored);
        selection.position=5;selection.layer=0;
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::invalid_selection);
        selection.layer=UINT32_MAX;
        GGML_ASSERT(target->kv_access()->kv_capture(selection,restored)==llama_kv_status::invalid_selection);
        selection.layer=1;selection.components=llama_kv_component::key;
        GGML_ASSERT(source->kv_access()->kv_capture(selection,restored)==llama_kv_status::success);
        GGML_ASSERT(target->kv_access()->kv_restore(*restored,llama_kv_component::value)==llama_kv_status::invalid_selection);
        {
            llama_kv_cache_iswa wrapped(*model,false,h,type,type,transposed,false,true,true,16,1,1,nullptr,
                [](int32_t layer){return layer>0;},nullptr,nullptr);
            GGML_ASSERT(wrapped.kv_access()==nullptr);
        }
        {
            std::unique_ptr<llama_model> different(llama_model_create(LLM_ARCH_QWEN3,llama_model_default_params()));
            different->hparams=h;different->layers.resize(3);
            llama_kv_cache incompatible(*different,false,different->hparams,type,type,transposed,false,true,16,1,0,
                LLAMA_SWA_TYPE_NONE,nullptr,[](int32_t layer){return layer>0;},nullptr,nullptr);
            mark(incompatible,0,5);fill(incompatible,200);
            GGML_ASSERT(incompatible.kv_access()->kv_restore(*original,llama_kv_component::both)==llama_kv_status::incompatible_snapshot);
        }
        {
            auto temporary=make();mark(*temporary,0,5);fill(*temporary,20);
            auto request=selection;request.components=llama_kv_component::both;
            llama_kv_snapshot_ptr owned;
            GGML_ASSERT(temporary->kv_access()->kv_capture(request,owned)==llama_kv_status::success);
            std::vector<float> preserved;
            llama_kv_snapshot_values(owned,llama_kv_component::key,preserved);
            temporary.reset();
            GGML_ASSERT(target->kv_access()->kv_restore(*owned,llama_kv_component::both)==llama_kv_status::success);
            llama_kv_snapshot_ptr after;
            GGML_ASSERT(target->kv_access()->kv_capture(request,after)==llama_kv_status::success);
            std::vector<float> copied;
            llama_kv_snapshot_values(after,llama_kv_component::key,copied);GGML_ASSERT(copied==preserved);
        }
        {
            llama_kv_cache dummy(*model,true,h,type,type,transposed,false,true,16,1,0,
                LLAMA_SWA_TYPE_NONE,nullptr,[](int32_t layer){return layer>0;},nullptr,nullptr);
            mark(dummy,0,5);
            GGML_ASSERT(dummy.kv_access()->kv_capture(selection,restored)==llama_kv_status::unsupported_layout);
        }
        auto shared=make(2);mark(*shared,0,5);
        GGML_ASSERT(shared->kv_access()->kv_capture(selection,restored)==llama_kv_status::shared_storage);
        auto swa=make(1,8);mark(*swa,0,5);
        GGML_ASSERT(swa->kv_access()->kv_capture(selection,restored)!=llama_kv_status::success);
        auto reused=make(1,0,[](int32_t layer){return layer==2?1:-1;});mark(*reused,0,5);
        GGML_ASSERT(reused->kv_access()->kv_capture(selection,restored)==llama_kv_status::shared_storage);
    }
    h.n_embd_head_v_full=6;
    {
        llama_kv_cache mixed(*model,false,h,GGML_TYPE_F16,GGML_TYPE_F32,true,false,true,16,1,0,
            LLAMA_SWA_TYPE_NONE,nullptr,nullptr,nullptr,nullptr);
        mark(mixed,0,0);fill(mixed,10);
        llama_kv_selection request;request.position=0;
        llama_kv_snapshot_ptr snapshot;
        GGML_ASSERT(mixed.kv_access()->kv_capture(request,snapshot)==llama_kv_status::success);
        std::vector<float> values;
        GGML_ASSERT(llama_kv_snapshot_values(snapshot,llama_kv_component::value,values)==llama_kv_status::success);
        GGML_ASSERT(values.size()==12 && llama_kv_snapshot_metadata(snapshot).value_head_dim==6);
    }
    h.n_embd_head_k_full=16;h.n_embd_head_v_full=16;
    {
        llama_kv_cache quantized(*model,false,h,GGML_TYPE_Q8_0,GGML_TYPE_F16,false,false,true,16,1,0,
            LLAMA_SWA_TYPE_NONE,nullptr,nullptr,nullptr,nullptr);
        mark(quantized,0,0);
        llama_kv_selection selection;selection.position=0;
        llama_kv_snapshot_ptr snapshot;
        GGML_ASSERT(quantized.kv_access()->kv_capture(selection,snapshot)==llama_kv_status::unsupported_layout);
    }
    llama_kv_snapshot_ptr empty;
    GGML_ASSERT(llama_kv_capture(nullptr,{},empty)==llama_kv_status::invalid_selection);
    model.reset();llama_backend_free();
}
