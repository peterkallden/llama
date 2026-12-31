#include "file-record-adapters.h"

#include "agent/dataset/file-record-source.h"
#include "agent/tooling/adapters/support/adapter-support.h"
#include "data-adapters.h"
#include "hash/hash.h"

#include <ctime>
#include <filesystem>
#include <set>

namespace {
using json = nlohmann::ordered_json;

std::string hash(const std::string & value) {
    return hash_sha256_hex(value.data(), value.size());
}

common_tool_execution_result failure(const std::string & message) {
    const bool path_error = message.find("root") != std::string::npos || message.find("path") != std::string::npos;
    return common_adapter_validation_failure("tool.file_records.invalid", message,
        message + (path_error ? " Select a source with project.sources.list and use a path relative to its authorized root." : ""));
}

bool save(const common_native_tool_bindings & bindings,
          const std::string &                 kind,
          const std::string &                 dataset,
          const json &                        value,
          std::string &                       ref,
          std::string &                       error) {
    if (!bindings.resource_runtime.store) {
        error = "file records require the scoped resource store";
        return false;
    }
    agent_resource_put_request put;
    put.mime_type = "application/vnd.llama-agent.file-record-token+json";
    put.text      = json{
        { "kind",    kind    },
        { "dataset", dataset },
        { "value",   value   }
    }.dump();
    put.name            = "file-record-" + hash(put.text) + ".json";
    put.source_provider = "file-records";
    put.source_tool     = "dataset.open";
    put.scope           = bindings.tool_scope.project_id.empty() ? common_runtime_resource_scope::session :
                                                                   common_runtime_resource_scope::project;
    apply_agent_resource_runtime(bindings.resource_runtime, put);
    agent_resource_descriptor descriptor;
    if (!bindings.resource_runtime.store->put_text(put, descriptor, error)) {
        return false;
    }
    ref = descriptor.uri;
    return true;
}

bool load(const common_native_tool_bindings & bindings,
          const std::string &                 kind,
          const std::string &                 dataset,
          const std::string &                 ref,
          json &                              value,
          std::string &                       error) {
    if (!bindings.resource_runtime.store) {
        error = "file record resource store is unavailable";
        return false;
    }
    const auto authority = make_agent_resource_read_authority(bindings.resource_runtime, std::time(nullptr));
    agent_resource_descriptor descriptor;
    std::string               text;
    if (!bindings.resource_runtime.store->stat(ref, authority, descriptor, error) ||
        descriptor.mime_type != "application/vnd.llama-agent.file-record-token+json" ||
        descriptor.source_provider != "file-records" || descriptor.source_tool != "dataset.open" ||
        !bindings.resource_runtime.store->read_text(ref, authority, 8 * 1024 * 1024, text, error)) {
        return false;
    }
    const auto token = json::parse(text, nullptr, false);
    if (!token.is_object() || token.value("kind", std::string{}) != kind ||
        token.value("dataset", std::string{}) != dataset) {
        error = "cursor or record reference belongs to another operation or dataset";
        return false;
    }
    value = token.at("value");
    return true;
}

bool source_root(const common_native_tool_bindings & bindings,
                 const json &                        source,
                 std::string &                       root,
                 std::string &                       error) {
    if (source.value("namespace", std::string{}) != bindings.tool_scope.namespace_id ||
        source.value("project", std::string{}) != bindings.tool_scope.project_id ||
        (bindings.tool_scope.project_id.empty() &&
         source.value("session", std::string{}) != bindings.tool_scope.session_id)) {
        error = "file dataset is outside the current scope";
        return false;
    }
    auto       resolved = bindings;
    const auto id       = source.value("project_source_id", std::string{});
    if (!id.empty() && bindings.resolve_project_source) {
        if (!bindings.resolve_project_source(id, "", resolved, error)) {
            return false;
        }
    } else if (!id.empty() && (!bindings.project_source.is_object() ||
                               bindings.project_source.value("source_id", std::string{}) != id)) {
        error = "file source authority is unavailable";
        return false;
    }
    if (resolved.repository_root.empty()) {
        error = "file source has no authorized root";
        return false;
    }
    root = resolved.repository_root;
    std::error_code ec;
    const auto      current = std::filesystem::canonical(root, ec).generic_string();
    if (ec || hash(current) != source.value("root_fingerprint", std::string{})) {
        error = "source root changed; reopen the file dataset";
        return false;
    }
    return true;
}

// Publish through the existing data-store ingestion seam, only after a complete
// bounded snapshot. Positional columns retain their original order.
common_tool_execution_result materialize(const common_native_tool_bindings &     bindings,
                                         const common_agent_dataset_descriptor & parent,
                                         const json &                            request,
                                         const json &                            result) {
    const auto uri = request.value("result_dataset", std::string{});
    if (!common_agent_dataset_uri_is_current_turn(uri, bindings.resource_runtime.turn_id)) {
        return failure("result_dataset must be a new dataset://agent/turn/<current-turn>/... URI");
    }
    if (!result.value("complete", false) || result.value("rejected_count", size_t(0)) || request.contains("cursor")) {
        return failure("materialization requires one bounded complete snapshot, without a continuation cursor");
    }
    const auto &                                     columns = result.at("columns");
    const auto &                                     rows    = result.at("rows");
    std::vector<std::pair<std::string, std::string>> values;
    for (size_t i = 0; i < rows.size(); ++i) {
        json object = json::object();
        for (size_t j = 0; j < columns.size(); ++j) {
            object[columns[j].get<std::string>()] = rows[i][j];
        }
        if (!object.value("record_complete", false) || !object.value("source_record_complete", false)) {
            return failure(
                "cannot materialize excerpted or provisional records; narrow the query or read full records");
        }
        values.emplace_back(std::to_string(i), object.dump());
    }
    common_agent_dataset_descriptor descriptor;
    descriptor.ref.uri                     = uri;
    descriptor.ref.name                    = uri.substr(uri.find_last_of('/') + 1);
    descriptor.ref.row_count               = rows.size();
    descriptor.ref.column_count            = columns.size();
    descriptor.ref.source_resource_uri     = parent.ref.source_resource_uri;
    descriptor.ref.content_hash            = hash(result.dump());
    descriptor.origin.kind                 = "derived";
    descriptor.lineage.parent_dataset_uris = { parent.ref.uri };
    descriptor.lineage.operation           = "data.query";
    descriptor.lineage.operation_summary   = "Complete bounded file-record snapshot";
    descriptor.import_processor_id         = "file-record-query-v1";
    descriptor.import_processor_version    = "1";
    for (const auto & column : columns) {
        descriptor.columns.push_back({ column.get<std::string>(), common_agent_dataset_column_type::unknown, true });
    }
    std::string                     error;
    common_agent_dataset_descriptor existing;
    if (bindings.data_store->get_dataset_descriptor(uri, existing, error)) {
        return failure("result_dataset already exists; choose a new URI");
    }
    if (!validate_common_agent_dataset_descriptor(descriptor, common_agent_dataset_limits{}, error) ||
        !bindings.data_store->put_rows(uri, values, error) ||
        !bindings.data_store->put_dataset_descriptor(descriptor, error)) {
        return failure(error);
    }
    auto response = common_adapter_success_json({
        { "dataset",         uri                          },
        { "materialized",    true                         },
        { "row_count",       rows.size()                  },
        { "columns",         columns                      },
        { "source_dataset",  parent.ref.uri               },
        { "coverage_ranges", result.at("coverage_ranges") }
    });
    response.dataset_refs.push_back(descriptor.ref);
    return response;
}

common_tool_execution_result execute(const common_native_tool_bindings &     bindings,
                                     const std::string &                     operation,
                                     const json &                            arguments,
                                     const common_agent_dataset_descriptor & descriptor) {
    try {
        const auto  source = json::parse(descriptor.ref.source_request_json);
        std::string root, error;
        if (!source_root(bindings, source, root, error)) {
            return failure(error);
        }
        common_agent_file_record_source provider(root);
        const auto                      dataset = descriptor.ref.uri;
        if (operation == "dataset.schema" || operation == "dataset.inspect") {
            json columns = json::array();
            for (const auto & col : descriptor.columns) {
                columns.push_back({
                    { "name",     col.name  },
                    { "type",     "unknown" },
                    { "nullable", true      }
                });
            }
            auto response = common_adapter_success_json({
                { "dataset",         dataset                            },
                { "name",            descriptor.ref.name                },
                { "columns",         columns                            },
                { "rows",            nullptr                            },
                { "count_kind",      "unknown"                          },
                { "storage_mode",    "virtual"                          },
                { "schema_complete", false                              },
                { "schema_scope",    "bounded_probe"                    },
                { "parser_profile",  source["parser_profile"]           },
                { "source",          descriptor.ref.source_resource_uri }
            });
            response.dataset_refs.push_back(descriptor.ref);
            return response;
        }
        if (operation == "dataset.record") {
            json       reference;
            const auto ref = arguments.value("record_ref", std::string{});
            if (!load(bindings, "record", dataset, ref, reference, error)) {
                return failure(error);
            }
            size_t offset = 0;
            if (arguments.contains("cursor")) {
                json cursor;
                if (!load(bindings, "fragment", dataset, arguments["cursor"], cursor, error)) {
                    return failure(error);
                }
                if (cursor.value("record_ref", std::string{}) != ref) {
                    return failure("fragment cursor belongs to another record");
                }
                offset = cursor.at("offset").get<size_t>();
            }
            json result;
            if (!provider.record(source, reference, offset, result, error)) {
                return failure(error);
            }
            result.erase("fields");
            result["record_ref"] = ref;
            if (!result.value("record_complete", false)) {
                std::string cursor;
                if (!save(bindings, "fragment", dataset,
                          {
                              { "record_ref", ref                   },
                              { "offset",     result["next_offset"] }
                },
                          cursor, error)) {
                    return failure(error);
                }
                result["next_cursor"] = cursor;
            }
            result.erase("next_offset");
            result["dataset"] = dataset;
            auto response     = common_adapter_success_json(result);
            response.dataset_refs.push_back(descriptor.ref);
            return response;
        }
        if (operation != "data.query") {
            return failure(
                "streaming file sources support data.query and dataset.record only; use data.query materialize:true "
                "for a bounded complete snapshot before other operations");
        }
        json cursor = json::object(), effective = arguments;
        if (arguments.contains("cursor")) {
            json token;
            if (!load(bindings, "query", dataset, arguments["cursor"], token, error)) {
                return failure(error);
            }
            cursor    = token.at("state");
            effective = token.at("request");
            for (const auto & field : arguments.items()) {
                effective[field.key()] = field.value();
            }
        }
        if (!normalize_common_agent_dataset_tool_arguments("data.query", effective, error)) {
            return failure(error);
        }
        const bool publish             = effective.value("materialize", false);
        const auto publication_request = effective;
        effective.erase("materialize");
        effective.erase("result_dataset");
        json result, next;
        if (!provider.query(source, effective, cursor, result, next, error)) {
            return failure(error);
        }
        auto & columns   = result["columns"];
        size_t ref_index = columns.size();
        for (size_t i = 0; i < columns.size(); ++i) {
            if (columns[i] == "record_ref") {
                ref_index = i;
            }
        }
        for (auto & row : result["rows"]) {
            if (ref_index >= row.size()) {
                continue;
            }
            std::string ref;
            if (!save(bindings, "record", dataset, row[ref_index], ref, error)) {
                return failure(error);
            }
            row[ref_index] = ref;
        }
        for (auto & rejected : result["rejected"]) {
            if (!rejected.contains("record_ref")) {
                continue;
            }
            std::string ref;
            if (!save(bindings, "record", dataset, rejected["record_ref"], ref, error)) {
                return failure(error);
            }
            rejected["record_ref"] = ref;
        }
        if (publish) {
            return materialize(bindings, descriptor, publication_request, result);
        }
        result["parser_profile"] = source["parser_profile"];
        result["parser_limitations"] =
            json::array({ "Declared continuation rules can be ambiguous for interleaved or unrecognized log formats; "
                          "the last multiline event is provisional." });
        json semantic = effective;
        semantic.erase("cursor");
        semantic.erase("poll");
        std::string ref;
        if (!save(bindings, "query", dataset,
                  {
                      { "state",   next     },
                      { "request", semantic }
        },
                  ref, error)) {
            return failure(error);
        }
        result["next_cursor"] = ref;
        if (!next.value("exhausted", false) || !next.value("pending", json::array()).empty()) {
            result["continue_cursor"] = ref;
        } else {
            result["poll_cursor"] = ref;
        }
        auto response = common_adapter_success_json(result);
        response.dataset_refs.push_back(descriptor.ref);
        return response;
    } catch (const std::exception & exception) {
        return failure(std::string("file dataset operation failed: ") + exception.what());
    }
}
}  // namespace

bool common_dispatch_file_record_operation(const common_native_tool_bindings & bindings,
                                           const std::string &                 operation,
                                           const json &                        arguments,
                                           common_tool_execution_result &      result) {
    if (!bindings.data_store || !arguments.value("dataset", json{}).is_string()) {
        return false;
    }
    common_agent_dataset_descriptor descriptor;
    std::string                     error;
    if (!bindings.data_store->get_dataset_descriptor(arguments["dataset"], descriptor, error) ||
        descriptor.ref.source_provider != "file-records") {
        return false;
    }
    common_tool_execution_result denied;
    const auto                   dataset_uri = descriptor.ref.uri;
    if (!common_authorize_dataset_reference(bindings, dataset_uri, descriptor, denied)) {
        result = denied;
        return true;
    }
    result = execute(bindings, operation, arguments, descriptor);
    return true;
}

bool common_try_register_file_record_adapter(const common_tool_definition &      definition,
                                             const common_native_tool_bindings & bindings,
                                             common_tool_registry &              registry,
                                             bool &                              installed,
                                             std::string &                       error) {
    if (definition.name != "dataset.open" && definition.name != "dataset.record") {
        return false;
    }
    installed = false;
    if (!bindings.data_store || !bindings.resource_runtime.store) {
        return true;
    }
    installed = common_adapter_register_definition(
        definition, registry,
        [bindings, name = definition.name](const std::string & input) {
            try {
                std::string error;
                json        arguments;
                if (!common_adapter_parse_object(input, arguments, error)) {
                    return failure(error);
                }
                if (name == "dataset.record") {
                    common_tool_execution_result result;
                    if (!common_dispatch_file_record_operation(bindings, name, arguments, result)) {
                        return failure("dataset.record requires a file-record dataset");
                    }
                    return result;
                }
                common_agent_file_record_source provider(bindings.repository_root);
                json                            source;
                if (!provider.open(arguments, source, error)) {
                    return failure(error);
                }
                source["project_source_id"] = bindings.project_source.is_object() ?
                                                  bindings.project_source.value("source_id", std::string{}) :
                                                  std::string{};
                source["namespace"]         = bindings.tool_scope.namespace_id;
                source["project"]           = bindings.tool_scope.project_id;
                source["session"]           = bindings.tool_scope.session_id;
                std::error_code ec;
                source["root_fingerprint"] =
                    hash(std::filesystem::canonical(bindings.repository_root, ec).generic_string());
                if (ec) {
                    return failure("authorized file root is unavailable");
                }
                common_agent_dataset_descriptor descriptor;
                descriptor.ref.uri                   = "dataset://files/" + hash(source.dump());
                descriptor.ref.name                  = "File records";
                descriptor.ref.source_provider       = "file-records";
                descriptor.ref.source_operation      = name;
                descriptor.ref.source_request_json   = source.dump();
                descriptor.ref.storage_mode          = common_agent_dataset_storage_mode::virtual_;
                descriptor.ref.count_kind            = common_agent_dataset_count_kind::unknown;
                descriptor.ref.source_representation = "file-records:" + arguments["parser_profile"].get<std::string>();
                descriptor.origin.kind               = "file-records";
                descriptor.read_context_id           = "file-records:" + hash(source.dump());
                descriptor.capabilities              = { "data.query", "dataset.schema", "dataset.record" };
                json       sample, next;
                const json preview = {
                    { "dataset",        descriptor.ref.uri },
                    { "limit",          3                  },
                    { "max_scan_bytes", 65536              }
                };
                if (!provider.query(source, preview, json::object(), sample, next, error)) {
                    return failure(error);
                }
                std::set<std::string> seen;
                for (const auto & col : sample["columns"]) {
                    const auto name = col.get<std::string>();
                    if (name == "record_ref" || !seen.insert(name).second) {
                        continue;
                    }
                    descriptor.columns.push_back({ name, common_agent_dataset_column_type::unknown, true });
                }
                if (!seen.count("message")) {
                    descriptor.columns.push_back({ "message", common_agent_dataset_column_type::string, true });
                }
                descriptor.ref.column_count = descriptor.columns.size();
                std::string receipt;
                if (!save(bindings, "source", descriptor.ref.uri, source, receipt, error)) {
                    return failure(error);
                }
                descriptor.ref.source_resource_uri = receipt;
                if (!bindings.data_store->put_dataset_descriptor(descriptor, error)) {
                    return failure(error);
                }
                json columns = json::array();
                for (const auto & col : descriptor.columns) {
                    columns.push_back({
                        { "name", col.name  },
                        { "type", "unknown" }
                    });
                }
                auto response = common_adapter_success_json({
                    { "dataset",         descriptor.ref.uri                                              },
                    { "name",            descriptor.ref.name                                             },
                    { "storage_mode",    "virtual"                                                       },
                    { "count_kind",      "unknown"                                                       },
                    { "parser_profile",  source["parser_profile"]                                        },
                    { "schema_complete", false                                                           },
                    { "columns",         columns                                                         },
                    { "source_files",    arguments["paths"]                                              },
                    { "limitations",
                     json::array(
                          { "Parser profiles use declared continuation rules; unrecognized or interleaved records may "
                            "have uncertain boundaries. The last multiline record remains provisional.",
                            "Record count is unknown. No source file was imported into the database." }) }
                });
                response.dataset_refs.push_back(descriptor.ref);
                return response;
            } catch (const std::exception & exception) {
                return failure(exception.what());
            }
        },
        error);
    return true;
}
