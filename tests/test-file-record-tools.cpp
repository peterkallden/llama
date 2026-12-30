#include "agent/tooling/adapters/families/data-adapters.h"
#include "tools/agent/data/agent-data-store-cozo.h"
#ifdef LLAMA_AGENT_DATA_USE_SQLITE
#    include "tools/agent/data/agent-data-store-sqlite.h"
#endif
#include "tools/agent/resource/agent-resource-store.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using json = nlohmann::ordered_json;

static void check(bool value, const std::string & error) {
    if (!value) {
        throw std::runtime_error(error);
    }
}

static void exercise(common_agent_data_store & store, const std::filesystem::path & root) {
    std::string                  error;
    common_tool_catalog          catalog;
    common_tool_bootstrap_result bootstrap;
    check(catalog.bootstrap("developer-read", bootstrap, error), error);
    agent_catalogued_resource_store resources(std::make_shared<agent_in_memory_blob_store>(),
                                              std::make_unique<agent_in_memory_resource_catalog>());
    common_native_tool_bindings     bindings;
    bindings.data_store                    = &store;
    bindings.repository_root               = root.string();
    bindings.tool_scope.namespace_id       = "local";
    bindings.tool_scope.project_id         = "file-tools";
    bindings.tool_scope.session_id         = "test";
    bindings.resource_runtime.store        = &resources;
    bindings.resource_runtime.namespace_id = "local";
    bindings.resource_runtime.project_id   = "file-tools";
    bindings.resource_runtime.session_id   = "test";
    bindings.resource_runtime.turn_id      = "test";
    bool source_allowed                    = true;
    bindings.project_source                = {
        { "source_id", "file-test-source" }
    };
    bindings.resolve_project_source = [&](const std::string &           id, const std::string &,
                                          common_native_tool_bindings & resolved, std::string & reason) {
        if (!source_allowed || id != "file-test-source") {
            reason = "source revoked";
            return false;
        }
        resolved = bindings;
        return true;
    };
    common_tool_registry registry;
    bool                 installed = false;
    for (const auto * name : { "dataset.open", "dataset.record", "dataset.schema", "data.query", "data.aggregate" }) {
        const auto * def = catalog.find_definition(name);
        check(def != nullptr, "missing file tool contract");
        check(common_try_register_data_tool_adapter(*def, bindings, registry, installed, error) && installed, error);
    }
    auto call = [&](const std::string & name, const json & args) {
        const auto response = registry.execute({ name, args.dump() });
        check(response.ok, name + " " + args.dump() + ": " + response.output + " " + response.safe_summary + " " +
                               response.raw_diagnostic);
        return json::parse(response.output);
    };
    const auto opened  = call("dataset.open", {
                                                  { "paths",          { "events.log" } },
                                                  { "parser_profile", "java"           }
    });
    const auto dataset = opened.at("dataset").get<std::string>();
    check(opened["storage_mode"] == "virtual" && opened["count_kind"] == "unknown", "file source was materialized");
    const auto schema = call("dataset.schema", {
                                                   { "dataset", dataset }
    });
    check(schema.dump().find("message") != std::string::npos, "file schema absent");
    const auto query =
        call("data.query",
             {
                 { "dataset", dataset                                                                             },
                 { "where",
                  json::array({ { { "field", "message" }, { "operator", "contains" }, { "value", "refused" } } }) },
                 { "limit",   1                                                                                   }
    });
    check(query["row_count"] == 1, "tool filtering lost exception");
    size_t ref_index = 0;
    while (query["columns"][ref_index] != "record_ref") {
        ++ref_index;
    }
    const auto ref = query["rows"][0][ref_index];
    check(ref.is_string() && ref.get<std::string>().find("resource://") != std::string::npos,
          "record reference is not host-issued");
    const auto record = call("dataset.record", {
                                                   { "dataset",    dataset },
                                                   { "record_ref", ref     }
    });
    check(
        record["text"].get<std::string>().find("Caused by:") != std::string::npos && record["record_complete"] == true,
        "tool did not retrieve whole stacktrace");
    check(!registry
               .execute({
                   "dataset.record", json{ { "dataset", dataset }, { "record_ref", "made-up" } }
                    .dump()
    })
               .ok,
          "invented record reference accepted");
    const auto other = call("dataset.open", {
                                                { "paths",          { "events.log" } },
                                                { "parser_profile", "lines"          }
    });
    check(!registry
               .execute({
                   "dataset.record", json{ { "dataset", other["dataset"] }, { "record_ref", ref } }
                    .dump()
    })
               .ok,
          "record reference transplanted across datasets");
    const auto more = call("data.query", {
                                             { "dataset", dataset              },
                                             { "cursor",  query["next_cursor"] }
    });
    check(more["row_count"] == 0, "cursor changed predicate or repeated results");
    check(!registry
               .execute({
                   "data.query",
                   json{ { "dataset", dataset }, { "cursor", query["next_cursor"] }, { "where", json::array() } }
                       .dump()
    })
               .ok,
          "query cursor accepted predicate replacement");
    check(!registry
               .execute({
                   "data.aggregate",
                   json{ { "dataset", dataset },
                        { "measures", json::array({ { { "function", "count" }, { "column", "*" } } }) } }
                       .dump()
    })
               .ok,
          "aggregate silently scanned a virtual log");
    const auto materialized = call("data.query", {
                                                     { "dataset",        other["dataset"]                         },
                                                     { "materialize",    true                                     },
                                                     { "result_dataset", "dataset://agent/turn/test/log-snapshot" }
    });
    check(materialized["materialized"] == true, "explicit complete snapshot was not materialized");
    const auto snapshot = call("data.query", {
                                                 { "dataset", materialized["dataset"] },
                                                 { "limit",   2                       }
    });
    check(snapshot["rows"].size() == 2, "materialized snapshot cannot use existing query backend");
#ifdef LLAMA_MEMORY_USE_COZO
    if (dynamic_cast<common_agent_cozo_data_store *>(&store)) {
        const auto aggregated = call(
            "data.aggregate",
            {
                { "dataset",  materialized["dataset"]                                                             },
                { "measures", json::array({ { { "function", "count" }, { "column", "*" }, { "as", "events" } } }) }
        });
        check(aggregated.dump().find("events") != std::string::npos,
              "materialized snapshot cannot use existing aggregation backend");
    }
#endif
    check(!registry
               .execute({
                   "data.query", json{ { "dataset", other["dataset"] },
                                      { "limit", 1 },
                                      { "materialize", true },
                                      { "result_dataset", "dataset://agent/turn/test/incomplete" } }
                                     .dump()
    })
               .ok,
          "partial head was materialized");
    check(!registry
               .execute({
                   "data.query", json{ { "dataset", dataset },
                                      { "materialize", true },
                                      { "result_dataset", "dataset://agent/turn/test/provisional" } }
                                     .dump()
    })
               .ok,
          "provisional multiline source was materialized");
    source_allowed = false;
    check(!registry.execute({ "data.query", json{ { "dataset", dataset } }.dump() }).ok,
          "revoked project source remained readable");
    source_allowed = true;
    common_agent_dataset_descriptor descriptor;
    check(store.get_dataset_descriptor(dataset, descriptor, error), error);
    const auto original_request        = descriptor.ref.source_request_json;
    descriptor.ref.source_request_json = "{}";
    check(store.put_dataset_descriptor(descriptor, error), error);
    check(!registry.execute({ "data.query", json{ { "dataset", dataset } }.dump() }).ok,
          "malformed or out-of-scope source accepted");
    descriptor.ref.source_request_json = original_request;
    check(store.put_dataset_descriptor(descriptor, error), error);
    check(!registry.execute({ "dataset.open", R"({"paths":["../escape.log"],"parser_profile":"lines"})" }).ok,
          "path traversal accepted");
}

int main() {
    const auto root =
        std::filesystem::temp_directory_path() /
        ("file-tools-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    try {
        std::ofstream(root / "events.log")
            << "ERROR java.lang.RuntimeException: failed\n\tat Demo.main(Demo.java:2)\nCaused by: "
               "java.net.ConnectException: refused\n\tat Socket.connect(Socket.java:1)\nINFO finished\n";
        std::string error;
#ifdef LLAMA_MEMORY_USE_COZO
        common_agent_cozo_data_store cozo;
        check(cozo.open((root / "cozo.db").string(), error), error);
        exercise(cozo, root);
        cozo.close();
#endif
#ifdef LLAMA_AGENT_DATA_USE_SQLITE
        common_agent_sqlite_data_store sqlite;
        check(sqlite.open((root / "sqlite.db").string(), error), error);
        exercise(sqlite, root);
        sqlite.close();
#endif
        std::filesystem::remove_all(root);
        std::cout << "file record tool contracts passed\n";
        return 0;
    } catch (const std::exception & exception) {
        std::cerr << exception.what() << '\n';
        std::filesystem::remove_all(root);
        return 1;
    }
}
