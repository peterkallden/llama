#include "llama-kv-cache.h"
#include "llama-kv-access-impl.h"
#include "llama-model.h"
#include "ggml-backend.h"
#include <algorithm>
#include <cstring>
#include <limits>

namespace {
bool selected(llama_kv_component mask, llama_kv_component part) {
    return (uint8_t(mask)&uint8_t(part)) != 0;
}
bool plain(ggml_tensor * tensor) {
    return tensor && (tensor->type==GGML_TYPE_F16 || tensor->type==GGML_TYPE_F32) &&
        tensor->buffer && tensor->data && ggml_backend_buffer_get_size(tensor->buffer)>0 &&
        ggml_backend_buffer_is_host(tensor->buffer);
}
// Cache-native element order is [KV head][head dimension]. V may be physically
// transposed; callers never see the cell stride or the tensor allocation.
bool spans(ggml_tensor * tensor, size_t count, size_t cell, size_t capacity, bool transposed,
        std::vector<size_t> & offsets) {
    const size_t unit=ggml_type_size(tensor->type), bytes=ggml_nbytes(tensor);
    if (!unit || !count || !capacity || count>bytes/unit || cell>=capacity ||
        tensor->ne[1]!=int64_t(capacity) || tensor->ne[0]<int64_t(count) || !ggml_is_contiguous(tensor)) return false;
    const size_t limit=std::numeric_limits<size_t>::max();
    const size_t cell_stride=transposed?unit:tensor->nb[1];
    if (!cell_stride || cell>limit/cell_stride || capacity>limit/unit) return false;
    const size_t base=cell*cell_stride;
    const size_t stride=transposed?capacity*unit:tensor->nb[0];
    if (!stride) return false;
    if (base>bytes || unit>bytes-base || (count && count-1>(bytes-base-unit)/stride)) return false;
    offsets.resize(count);
    for (size_t i=0;i<count;++i) offsets[i]=base+i*stride;
    return true;
}
void read(ggml_tensor * tensor, const std::vector<size_t> & offsets, std::vector<uint8_t> & bytes) {
    const size_t unit=ggml_type_size(tensor->type);
    bytes.resize(offsets.size()*unit);
    for (size_t i=0;i<offsets.size();++i) ggml_backend_tensor_get(tensor,bytes.data()+i*unit,offsets[i],unit);
}
void write(ggml_tensor * tensor, const std::vector<size_t> & offsets, const std::vector<uint8_t> & bytes) {
    const size_t unit=ggml_type_size(tensor->type);
    for (size_t i=0;i<offsets.size();++i) ggml_backend_tensor_set(tensor,bytes.data()+i*unit,offsets[i],unit);
}
}

llama_kv_status llama_kv_cache::kv_capture(const llama_kv_selection & selection, llama_kv_snapshot_ptr & output) const {
    output.reset();
    if (uint8_t(selection.components)<1 || uint8_t(selection.components)>3 || selection.sequence!=0 || selection.position<0 || selection.layer>=hparams.n_layer_all)
        return llama_kv_status::invalid_selection;
    if (n_swa || swa_type!=LLAMA_SWA_TYPE_NONE || is_indexer || get_has_shift() || !sc_info.empty())
        return llama_kv_status::unsupported;
    if (!supports_rewind_last()) return llama_kv_status::shared_storage;
    const auto entry=map_layer_ids.find(selection.layer);
    if (entry==map_layer_ids.end()) return llama_kv_status::invalid_selection;
    if (std::count_if(map_layer_ids.begin(),map_layer_ids.end(),[&](const auto & item){return item.second==entry->second;})!=1)
        return llama_kv_status::shared_storage;
    const auto & layer=layers[entry->second];
    if (!plain(layer.k_stream[0]) || !plain(layer.v_stream[0]) || layer.k_scale || layer.v_scale || is_indexer)
        return llama_kv_status::unsupported_layout;
    const auto & positions=v_cells[0].seq_pos_get(selection.sequence);
    auto position=positions.lower_bound({selection.position,0});
    if (position==positions.end() || position->first!=selection.position) return llama_kv_status::position_missing;
    auto next=std::next(position);
    if (next!=positions.end() && next->first==selection.position) return llama_kv_status::unsupported_layout;
    const auto cell=position->second;
    std::vector<size_t> key_offsets,value_offsets;
    if (!spans(layer.k_stream[0],hparams.n_embd_k_gqa(selection.layer),cell,v_cells[0].size(),false,key_offsets) ||
        !spans(layer.v_stream[0],hparams.n_embd_v_gqa(selection.layer),cell,v_cells[0].size(),v_trans,value_offsets))
        return llama_kv_status::unsupported_layout;
    auto snapshot=std::make_shared<llama_kv_snapshot>();
    snapshot->model=&model;
    auto & metadata=snapshot->metadata;
    metadata.selection=selection;
    metadata.key_type=layer.k->type;metadata.value_type=layer.v->type;
    metadata.heads=hparams.n_head_kv(selection.layer);
    metadata.key_head_dim=hparams.n_embd_head_k(selection.layer);
    metadata.value_head_dim=hparams.n_embd_head_v(selection.layer);
    metadata.key_rotation=n_rot_k;metadata.value_rotation=n_rot_v;
    if (selected(selection.components,llama_kv_component::key)) read(layer.k_stream[0],key_offsets,snapshot->key);
    if (selected(selection.components,llama_kv_component::value)) read(layer.v_stream[0],value_offsets,snapshot->value);
    output=std::move(snapshot);
    return llama_kv_status::success;
}

llama_kv_status llama_kv_cache::kv_restore(const llama_kv_snapshot & snapshot, llama_kv_component components) {
    if (uint8_t(components)<1 || uint8_t(components)>3 ||
        (uint8_t(components)&uint8_t(snapshot.metadata.selection.components))!=uint8_t(components))
        return llama_kv_status::invalid_selection;
    auto selection=snapshot.metadata.selection;
    selection.components=components;
    llama_kv_snapshot_ptr current;
    const auto status=kv_capture(selection,current);
    if (status!=llama_kv_status::success) return status;
    const auto & a=snapshot.metadata;const auto & b=current->metadata;
    if (snapshot.model!=&model || a.key_type!=b.key_type || a.value_type!=b.value_type ||
        a.heads!=b.heads || a.key_head_dim!=b.key_head_dim || a.value_head_dim!=b.value_head_dim ||
        a.key_rotation!=b.key_rotation || a.value_rotation!=b.value_rotation ||
        (selected(components,llama_kv_component::key) && snapshot.key.size()!=current->key.size()) ||
        (selected(components,llama_kv_component::value) && snapshot.value.size()!=current->value.size()))
        return llama_kv_status::incompatible_snapshot;
    const auto & layer=layers[map_layer_ids.at(selection.layer)];
    const auto cell=v_cells[0].seq_pos_get(selection.sequence).lower_bound({selection.position,0})->second;
    std::vector<size_t> key_offsets,value_offsets;
    if (!spans(layer.k_stream[0],hparams.n_embd_k_gqa(selection.layer),cell,v_cells[0].size(),false,key_offsets) ||
        !spans(layer.v_stream[0],hparams.n_embd_v_gqa(selection.layer),cell,v_cells[0].size(),v_trans,value_offsets))
        return llama_kv_status::unsupported_layout;
    // All validation and allocations complete before the first synchronous CPU write.
    if (selected(components,llama_kv_component::key)) write(layer.k_stream[0],key_offsets,snapshot.key);
    if (selected(components,llama_kv_component::value)) write(layer.v_stream[0],value_offsets,snapshot.value);
    return llama_kv_status::success;
}
