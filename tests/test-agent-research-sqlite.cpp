#include "tools/agent/data/agent-data-store-sqlite.h"
#include "agent/dataset/dataset-json.h"
#include <filesystem>
#include <iostream>

#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " << error << '\n'; return 1; } } while (0)

int main() {
    const auto path = std::filesystem::temp_directory_path() / "llama-agent-research-sqlite-contract.db";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    std::string error;
    common_agent_scope scope; scope.namespace_id = "ns"; scope.session_id = "session"; scope.project_id = "project";
    common_agent_research_draft_ref draft;
    draft.research_id = "research"; draft.draft_id = "draft"; draft.owner_session_id = scope.session_id;
    draft.draft_revision = 1; draft.payload_uri = "agent-resource://resource/1"; draft.payload_fingerprint = "hash";
    common_agent_sqlite_data_store store;
    REQUIRE(store.open(path.string(), error));
    common_agent_dataset_descriptor dataset;
    dataset.ref.uri = "dataset://remote/events";
    dataset.ref.name = "Events";
    dataset.ref.column_count = 1;
    dataset.ref.source_representation = "api:query";
    dataset.ref.source_provider = "events-api";
    dataset.ref.source_operation = "listEvents";
    dataset.ref.source_request_json = R"({"limit":10})";
    dataset.ref.storage_mode = common_agent_dataset_storage_mode::virtual_;
    dataset.ref.count_kind = common_agent_dataset_count_kind::unknown;
    dataset.columns = {{"event_id", common_agent_dataset_column_type::integer, false}};
    dataset.capabilities = {"query"};
    dataset.read_context_id = "private-read-context";
    dataset.source_sheet_index = 0;
    REQUIRE(store.put_dataset_descriptor(dataset, error));
    common_agent_dataset_descriptor restored_dataset;
    REQUIRE(store.get_dataset_descriptor(dataset.ref.uri, restored_dataset, error));
    REQUIRE(common_agent_dataset_descriptor_to_json(restored_dataset) == common_agent_dataset_descriptor_to_json(dataset));
    common_agent_research_draft_ref saved; bool already = false;
    REQUIRE(store.save_research_draft(scope, draft, 0, saved, already, error) && !already);
    REQUIRE(store.save_research_draft(scope, draft, 0, saved, already, error) && already);
    auto conflicting = draft; conflicting.payload_fingerprint = "other";
    REQUIRE(!store.save_research_draft(scope, conflicting, 0, saved, already, error));
    error.clear(); store.close();
    REQUIRE(store.open(path.string(), error));
    REQUIRE(store.get_dataset_descriptor(dataset.ref.uri, restored_dataset, error));
    REQUIRE(restored_dataset.capabilities == dataset.capabilities && restored_dataset.read_context_id == dataset.read_context_id);
    std::vector<common_agent_dataset_descriptor> datasets;
    REQUIRE(store.list_dataset_descriptors(datasets, error) && datasets.size() == 1);
    REQUIRE(common_agent_dataset_descriptor_to_json(datasets[0]) == common_agent_dataset_descriptor_to_json(dataset));
    REQUIRE(store.get_research_draft("draft", scope, saved, error) && saved.payload_uri == draft.payload_uri);
    auto other = scope; other.session_id = "other";
    REQUIRE(!store.get_research_draft("draft", other, saved, error));
    error.clear();
    common_agent_research_revision_ref revision;
    revision.research_id = "research"; revision.revision = 1; revision.payload_uri = draft.payload_uri;
    revision.payload_fingerprint = "hash"; revision.publication_id = "pub";
    common_agent_research_revision_ref published;
    REQUIRE(store.publish_research_revision(scope, revision, 0, published, already, error) && !already);
    REQUIRE(store.publish_research_revision(scope, revision, 0, published, already, error) && already);
    store.close(); REQUIRE(store.open(path.string(), error));
    REQUIRE(store.get_research_revision("research", 0, scope, published, error) && published.revision == 1);
    other.project_id = "other-project"; error.clear();
    REQUIRE(!store.get_research_revision("research", 0, other, published, error));
    store.close(); std::filesystem::remove(path, ignored);
    return 0;
}
