#pragma once

#include "resource/resource-contract.h"
#include "json-field-mapping.h"

// Public descriptor projection. Persistence metadata is deliberately separate.
namespace common_resource_public_json {
using json = nlohmann::ordered_json;

template <typename Record, typename Visitor>
void metadata_fields(const Record & record, Visitor & visit) {
    visit("purpose", record.purpose);
    visit("content_summary", record.content_summary);
    visit("usage_hint", record.usage_hint);
    visit("limitations", record.limitations);
    visit("keywords", record.keywords);
    visit("entities", record.entities);
    visit("processing_cache_key", record.processing_cache_key);
    visit("declared_language", record.declared_language);
    visit("resolved_language", record.resolved_language);
    visit("language_confidence", record.language_confidence);
    visit("language_source", record.language_source);
}

template <typename Record, typename Visitor>
void lineage_fields(const Record & record, Visitor & visit) {
    visit("parent_uri", record.parent_uri);
    visit("chunk_index", record.chunk_index);
    visit("chunk_count", record.chunk_count);
    visit("byte_offset", record.byte_offset);
    visit("byte_length", record.byte_length);
    visit("overlap_bytes", record.overlap_bytes);
    visit("derivation", record.derivation);
}

template <typename Visitor>
void descriptor_fields(const agent_resource_descriptor & record, Visitor & visit, bool include_absent = false) {
    visit("uri", record.uri);
    visit("name", record.name);
    visit("description", record.description);
    visit("mime_type", record.mime_type);
    visit("size_bytes", record.size_bytes);
    visit("sha256", record.sha256);
    const std::string scope = common_runtime_resource_scope_name(record.scope);
    visit("scope", scope);
    visit.object("metadata", record.metadata, [](const auto & value, auto & nested) { metadata_fields(value, nested); });
    if (include_absent || !record.lineage.parent_uri.empty())
        visit.object("lineage", record.lineage, [](const auto & value, auto & nested) { lineage_fields(value, nested); });
}

inline json descriptor_to_json(const agent_resource_descriptor & record) {
    common_json_fields::json_writer writer;
    descriptor_fields(record, writer);
    return writer.value;
}

inline json descriptor_schema() {
    common_json_fields::schema_writer writer;
    descriptor_fields(agent_resource_descriptor{}, writer, true);
    return writer.value;
}
} // namespace common_resource_public_json
