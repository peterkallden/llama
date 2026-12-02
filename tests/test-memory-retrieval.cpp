#ifdef NDEBUG
#undef NDEBUG
#endif

#include "memory/memory-in-memory.h"
#include "memory/memory-retrieval.h"

#include <cassert>
#include <ctime>
#include <filesystem>
#include <chrono>
#ifdef LLAMA_MEMORY_USE_COZO
#include "memory/cozo/memory-cozo.h"
#endif
#ifdef LLAMA_MEMORY_USE_SQLITE
#include "memory/sqlite/memory-sqlite.h"
#endif

static common_memory_record make_record(const std::string & id, const std::string & content, float importance) {
    common_memory_record record;
    record.id = id;
    record.kind = common_memory_kind::fact;
    record.content = content;
    record.importance = importance;
    record.confidence = 1.0f;
    return record;
}

static void check_relevance(common_memory_store & store) {
    std::string error;
    const auto now = static_cast<int64_t>(std::time(nullptr)) + 60;
    auto put = [&](const std::string & id, const std::string & content) {
        auto record = make_record(id, content, 1.0f);
        record.scope = common_memory_scope::project; record.project_id = "retrieval-fixture";
        return record;
    };
    auto seed = put("seed", "repair target"); seed.embedding = {1.0f, 0.0f};
    assert(store.put(seed, error));
    assert(store.put(put("related", "linked observation"), error));
    assert(store.put(put("unrelated", "general working rule"), error));
    assert(store.relate("seed", "supports", "related", 1.0f, error));
    auto hidden = put("hidden", "forbiddenneedle"); hidden.project_id = "another-project";
    assert(store.put(hidden, error));
    assert(store.relate("hidden", "related", "unrelated", 1.0f, error));
    auto expired = put("expired", "expiredneedle"); expired.metadata["agent.temporal.v1.valid_to"] = std::to_string(now - 1);
    assert(store.put(expired, error));
    assert(store.relate("expired", "related", "unrelated", 1.0f, error));
    auto future = put("future", "futureneedle"); future.metadata["agent.temporal.v1.valid_from"] = std::to_string(now + 100);
    assert(store.put(future, error));
    assert(store.relate("future", "related", "unrelated", 1.0f, error));
    assert(store.put(put("old", "supersededneedle"), error));
    assert(store.put(put("new", "replacement observation"), error));
    assert(store.relate("new", "supersedes", "old", 1.0f, error));
    assert(store.relate("old", "related", "unrelated", 1.0f, error));
    common_memory_query query; query.scope = common_memory_scope::project; query.project_id = "retrieval-fixture";
    query.as_of = now; query.limit = 8; query.text = "repair";
    common_memory_retrieval retrieval(store);
    auto hits = retrieval.retrieve(query, error);
    assert(error.empty() && hits.size() == 2);
    bool related = false;
    for (const auto & hit : hits) {
        assert(hit.memory.id == "seed" || hit.memory.id == "related");
        if (hit.memory.id == "related") {
            related = true; assert(hit.graph_score > 0 && hit.semantic_score == 0 && hit.match_basis == "relations");
            assert(hit.matched_relations.size() == 1 && hit.matched_relations[0].from == "seed");
        } else assert(hit.match_basis == "text" && hit.matched_terms == std::vector<std::string>{"repair"});
    }
    assert(related);
    query.graph_depth = 0;
    hits = retrieval.retrieve(query, error); assert(hits.size() == 1 && hits[0].memory.id == "seed");
    query.graph_depth = 1;
    for (const auto * term : {"absentneedle", "forbiddenneedle", "expiredneedle", "supersededneedle", "futureneedle"}) {
        query.text = term; hits = retrieval.retrieve(query, error); assert(error.empty() && hits.empty());
    }
    query.text = "supersededneedle"; query.include_history = true;
    hits = retrieval.retrieve(query, error); assert(error.empty() && !hits.empty());
    query.text = "replacement";
    hits = retrieval.retrieve(query, error);
    bool historical_relation = false;
    for (const auto & hit : hits) if (hit.memory.id == "old") historical_relation = hit.graph_score > 0;
    assert(error.empty() && historical_relation);
    query.text = "supersededneedle";
    query.include_history = false; query.as_of = 1;
    hits = retrieval.retrieve(query, error);
    assert(error.empty() && hits.size() == 1 && hits[0].memory.id == "old" && hits[0].graph_score == 0);
    query.as_of = now; query.text.clear();
    hits = retrieval.retrieve(query, error); assert(error.empty() && !hits.empty());
    query.embedding = {1.0f, 0.0f};
    hits = retrieval.retrieve(query, error); assert(error.empty() && hits.size() == 2);
    query.embedding.clear();
    for (int i = 0; i < 20; ++i) {
        auto stale = put("stale-" + std::to_string(i), "alpha beta"); stale.metadata["agent.temporal.v1.valid_to"] = std::to_string(now - 1);
        assert(store.put(stale, error));
    }
    assert(store.put(put("current-partial", "alpha"), error));
    query.text = "alpha beta"; query.limit = 1;
    hits = retrieval.retrieve(query, error);
    assert(error.empty() && hits.size() == 1 && hits[0].memory.id == "current-partial");
    assert(store.put(put("weighted-target", "weighted recipient"), error));
    for (int i = 0; i < 10; ++i) {
        auto weak = put("weak-" + std::to_string(i), "weightedneedle"); weak.kind = common_memory_kind::decision;
        assert(store.put(weak, error)); assert(store.relate(weak.id, "supports", "weighted-target", 0.2f, error));
    }
    auto best = put("zz-best", "weightedneedle"); best.kind = common_memory_kind::decision;
    assert(store.put(best, error)); assert(store.relate(best.id, "supports", "weighted-target", 1.8f, error));
    query.text = "weightedneedle"; query.kind = common_memory_kind::fact;
    hits = retrieval.retrieve(query, error);
    assert(error.empty() && hits.size() == 1 && hits[0].memory.id == "weighted-target");
    assert(hits[0].graph_score > 0.89f && hits[0].matched_relations.size() == 1 && hits[0].matched_relations[0].from == "zz-best");
}

int main(int argc, char ** argv) {
#ifdef LLAMA_MEMORY_USE_COZO
    // Seed only a new temporary store for the model-free MCP transport smoke.
    if (argc == 3 && std::string(argv[1]) == "--seed-mcp-fixture") {
        if (std::filesystem::exists(argv[2])) return 2;
        std::string error; common_memory_cozo_store fixture;
        assert(fixture.open(argv[2], error));
        auto seed = make_record("fixture-seed", "fixture source evidence", 0.1f);
        seed.scope = common_memory_scope::project; seed.namespace_id = "context-smoke"; seed.project_id = "isolated";
        seed.created_at = static_cast<int64_t>(std::time(nullptr));
        auto related = seed; related.id = "fixture-related"; related.content = "linked observation";
        auto unrelated = seed; unrelated.id = "fixture-unrelated"; unrelated.content = "standing working rule"; unrelated.importance = 1.0f;
        assert(fixture.put(seed, error) && fixture.put(related, error) && fixture.put(unrelated, error));
        assert(fixture.relate(seed.id, "supports", related.id, 1.0f, error));
        return 0;
    }
#endif
    assert(argc == 1);
    std::string error;
    common_memory_in_memory_store store;
    assert(store.open("", error));
    assert(store.put(make_record("b", "same query term", 0.5f), error));
    assert(store.put(make_record("a", "same query term", 0.5f), error));
    assert(store.put(make_record("c", "different", 1.0f), error));

    common_memory_retrieval retrieval(store);
    common_memory_query query;
    query.text = "same query";
    query.limit = 2;
    query.minimum_score = 0.01f;

    auto hits = retrieval.retrieve(query, error);
    assert(hits.size() == 2);
    assert(hits[0].memory.id == "a");
    assert(hits[1].memory.id == "b");
    assert(hits[0].final_score >= hits[1].final_score);

    query.limit = 1;
    hits = retrieval.retrieve(query, error);
    assert(hits.size() == 1);

    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    auto prior = make_record("temporal-old", "temporal project preference", 0.8f);
    prior.metadata["agent.temporal.v1.observed_at"] = std::to_string(now - 200);
    prior.metadata["agent.temporal.v1.valid_from"] = std::to_string(now - 200);
    prior.metadata["agent.temporal.v1.valid_to"] = std::to_string(now - 1);
    auto current = make_record("temporal-current", "temporal project preference", 0.8f);
    current.metadata["agent.temporal.v1.observed_at"] = std::to_string(now);
    current.metadata["agent.temporal.v1.valid_from"] = std::to_string(now - 1);
    auto future = make_record("temporal-future", "temporal project preference", 0.8f);
    future.metadata["agent.temporal.v1.valid_from"] = std::to_string(now + 3600);
    assert(store.put(prior, error));
    assert(store.put(current, error));
    assert(store.put(future, error));
    assert(store.relate("temporal-current", "supersedes", "temporal-old", 1.0f, error));

    common_memory_query temporal_query;
    temporal_query.text = "temporal project preference";
    temporal_query.limit = 8;
    temporal_query.minimum_score = 0.01f;
    temporal_query.as_of = now + 2;
    auto current_hits = retrieval.retrieve(temporal_query, error);
    assert(error.empty());
    assert(current_hits.size() == 1 && current_hits[0].memory.id == "temporal-current");
    temporal_query.include_history = true;
    auto history_hits = retrieval.retrieve(temporal_query, error);
    assert(error.empty());
    bool saw_old = false, saw_current = false, saw_future = false;
    for (const auto & hit : history_hits) {
        saw_old |= hit.memory.id == "temporal-old";
        saw_current |= hit.memory.id == "temporal-current";
        saw_future |= hit.memory.id == "temporal-future";
    }
    assert(saw_old && saw_current && !saw_future);

    auto invalid = make_record("invalid-interval", "invalid temporal interval", 0.5f);
    invalid.metadata["agent.temporal.v1.valid_from"] = "20";
    invalid.metadata["agent.temporal.v1.valid_to"] = "10";
    assert(!store.put(invalid, error));

    common_memory_in_memory_store fixture; assert(fixture.open("", error)); check_relevance(fixture);
    const auto temporary = std::filesystem::temp_directory_path() / ("memory-relevance-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(temporary);
#ifdef LLAMA_MEMORY_USE_COZO
    { common_memory_cozo_store cozo; assert(cozo.open((temporary / "cozo.db").string(), error)); check_relevance(cozo); }
#endif
#ifdef LLAMA_MEMORY_USE_SQLITE
    { common_memory_sqlite_store sqlite; assert(sqlite.open((temporary / "sqlite.db").string(), error)); check_relevance(sqlite); }
#endif
    std::filesystem::remove_all(temporary);
    return 0;
}
