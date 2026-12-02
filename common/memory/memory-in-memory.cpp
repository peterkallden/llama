#include "memory/memory-in-memory.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <limits>
#include <set>
#include <sstream>
#include <ctime>

static std::string lowercase(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char) std::tolower(c); });
    return s;
}

static float text_score(const std::string & query, const common_memory_record & record) {
    if (query.empty()) {
        return 0.0f;
    }

    const std::string q = lowercase(query);
    const std::string hay = lowercase(record.content + " " + record.summary);
    std::istringstream iss(q);
    std::string term;
    size_t terms = 0;
    size_t matches = 0;
    while (iss >> term) {
        terms++;
        if (hay.find(term) != std::string::npos) {
            matches++;
        }
    }
    return terms == 0 ? 0.0f : (float) matches / (float) terms;
}

const char * common_memory_kind_name(common_memory_kind kind) {
    switch (kind) {
        case common_memory_kind::episode:     return "episode";
        case common_memory_kind::fact:        return "fact";
        case common_memory_kind::observation: return "observation";
        case common_memory_kind::reflection:  return "reflection";
        case common_memory_kind::procedure:   return "procedure";
        case common_memory_kind::constraint:  return "constraint";
        case common_memory_kind::decision:    return "decision";
        case common_memory_kind::goal:        return "goal";
        case common_memory_kind::preference:  return "preference";
    }
    return "episode";
}

bool common_memory_kind_parse(const std::string & value, common_memory_kind & out) {
    const std::string v = lowercase(value);
    if (v == "episode")     { out = common_memory_kind::episode; return true; }
    if (v == "fact")        { out = common_memory_kind::fact; return true; }
    if (v == "observation") { out = common_memory_kind::observation; return true; }
    if (v == "reflection")  { out = common_memory_kind::reflection; return true; }
    if (v == "procedure")   { out = common_memory_kind::procedure; return true; }
    if (v == "constraint")  { out = common_memory_kind::constraint; return true; }
    if (v == "decision")    { out = common_memory_kind::decision; return true; }
    if (v == "goal")        { out = common_memory_kind::goal; return true; }
    if (v == "preference")  { out = common_memory_kind::preference; return true; }
    return false;
}

const char * common_memory_scope_name(common_memory_scope scope) {
    switch (scope) {
        case common_memory_scope::turn:    return "turn";
        case common_memory_scope::session: return "session";
        case common_memory_scope::project: return "project";
        case common_memory_scope::global:  return "global";
    }
    return "session";
}

bool common_memory_scope_parse(const std::string & value, common_memory_scope & out) {
    const std::string v = lowercase(value);
    if (v == "turn")    { out = common_memory_scope::turn; return true; }
    if (v == "session") { out = common_memory_scope::session; return true; }
    if (v == "project") { out = common_memory_scope::project; return true; }
    if (v == "global")  { out = common_memory_scope::global; return true; }
    return false;
}

bool common_memory_scope_matches(const common_memory_record & record, const common_memory_query & query) {
    if (record.scope != query.scope || record.namespace_id != query.namespace_id) {
        return false;
    }
    switch (query.scope) {
        case common_memory_scope::turn:
            return !query.turn_id.empty() && record.turn_id == query.turn_id;
        case common_memory_scope::session:
            return !query.session_id.empty() && record.session_id == query.session_id;
        case common_memory_scope::project:
            return !query.project_id.empty() && record.project_id == query.project_id;
        case common_memory_scope::global:
            return query.global_opt_in;
    }
    return false;
}

float common_memory_cosine_similarity(const std::vector<float> & a, const std::vector<float> & b) {
    if (a.empty() || b.empty() || a.size() != b.size()) {
        return 0.0f;
    }

    double dot = 0.0;
    double na = 0.0;
    double nb = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (!std::isfinite(a[i]) || !std::isfinite(b[i])) {
            return 0.0f;
        }
        dot += (double) a[i] * (double) b[i];
        na += (double) a[i] * (double) a[i];
        nb += (double) b[i] * (double) b[i];
    }
    if (na <= std::numeric_limits<double>::epsilon() || nb <= std::numeric_limits<double>::epsilon()) {
        return 0.0f;
    }
    return (float) (dot / (std::sqrt(na) * std::sqrt(nb)));
}

bool common_memory_in_memory_store::open(const std::string &, std::string & error) {
    error.clear();
    opened = true;
    return true;
}

void common_memory_in_memory_store::close() {
    opened = false;
}

bool common_memory_in_memory_store::put(const common_memory_record & record, std::string & error) {
    if (!opened) {
        error = "memory store is not open";
        return false;
    }
    if (record.id.empty()) {
        error = "memory id must not be empty";
        return false;
    }
    common_memory_temporal_fields temporal;
    if (!common_memory_temporal_fields_read(record, temporal, error)) return false;
    records[record.id] = record;
    error.clear();
    return true;
}

std::optional<common_memory_record> common_memory_in_memory_store::get(const std::string & id, std::string & error) {
    if (!opened) {
        error = "memory store is not open";
        return std::nullopt;
    }
    error.clear();
    auto it = records.find(id);
    if (it == records.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::vector<common_memory_record> common_memory_in_memory_store::list(const common_memory_query & query, std::string & error) {
    if (!opened) { error = "memory store is not open"; return {}; }
    std::vector<common_memory_record> result;
    for (const auto & entry : records) if ((!query.kind || entry.second.kind == *query.kind) && common_memory_scope_matches(entry.second, query)) result.push_back(entry.second);
    error.clear();
    return result;
}

// Shared candidate scoring. Scope and temporal eligibility apply before graph
// propagation and limiting, so hidden or obsolete records cannot supply a match.
std::vector<common_memory_hit> common_memory_search_records(
        const std::vector<common_memory_record> & records, const std::vector<common_memory_relation> & relations,
        const common_memory_query & query, std::string & error) {
    error.clear();
    const auto as_of = query.as_of.value_or(static_cast<int64_t>(std::time(nullptr)));
    std::map<std::string, const common_memory_record *> scoped, eligible;
    for (const auto & record : records) if (common_memory_scope_matches(record, query)) scoped[record.id] = &record;
    std::set<std::string> superseded;
    for (const auto & edge : relations)
        if (edge.relation == "supersedes" && edge.created_at <= as_of && scoped.count(edge.from) && scoped.count(edge.to)) superseded.insert(edge.to);
    for (const auto & item : scoped) {
        common_memory_temporal_fields temporal;
        if (!common_memory_temporal_fields_read(*item.second, temporal, error)) return {};
        if (temporal.valid_from && *temporal.valid_from > as_of) continue;
        if (!query.include_history && ((temporal.valid_to && *temporal.valid_to <= as_of) || superseded.count(item.first))) continue;
        eligible[item.first] = item.second;
    }
    const bool searching = query.text.find_first_not_of(" \t\r\n") != std::string::npos || !query.embedding.empty();
    std::map<std::string, float> graph_scores;
    std::map<std::string, std::vector<common_memory_relation>> supporting;
    auto ordered_relations = relations;
    std::sort(ordered_relations.begin(), ordered_relations.end(), [](const auto & a, const auto & b) {
        return std::tie(a.from, a.relation, a.to, a.created_at) < std::tie(b.from, b.relation, b.to, b.created_at);
    });
    if (query.graph_depth > 0) for (const auto & edge : ordered_relations) {
        if (edge.created_at > as_of || !std::isfinite(edge.weight) ||
                !eligible.count(edge.from) || !eligible.count(edge.to)) continue;
        for (const auto & ends : {std::make_pair(edge.from, edge.to), std::make_pair(edge.to, edge.from)}) {
            const auto & seed = *eligible.at(ends.first);
            const float direct = std::max(text_score(query.text, seed), common_memory_cosine_similarity(query.embedding, seed.embedding));
            const float contribution = std::max(0.0f, edge.weight) * 0.5f;
            if (!(direct > 0.0f) || !(contribution > 0.0f)) continue;
            auto & best = graph_scores[ends.second];
            auto & paths = supporting[ends.second];
            if (contribution > best) { best = contribution; paths.clear(); }
            if (contribution == best && paths.size() < 8 && std::none_of(paths.begin(), paths.end(), [&](const auto & prior) {
                    return prior.from == edge.from && prior.relation == edge.relation && prior.to == edge.to;
                })) paths.push_back(edge);
        }
    }
    std::vector<common_memory_hit> hits;
    for (const auto & item : eligible) {
        const auto & record = *item.second;
        if (query.kind && record.kind != *query.kind) continue;
        const float semantic = query.embedding.empty() ? text_score(query.text, record) : common_memory_cosine_similarity(query.embedding, record.embedding);
        const float graph = graph_scores[item.first];
        const float score = std::max(semantic, graph);
        if (!std::isfinite(score) || (searching && !(score > 0.0f)) || score < query.minimum_score) continue;
        common_memory_hit hit;
        hit.memory = record; hit.semantic_score = semantic; hit.graph_score = graph; hit.final_score = score;
        hit.match_basis = semantic > 0.0f ? (query.embedding.empty() ? "text" : "embedding") : searching ? "relations" : "browse";
        if (semantic > 0.0f && graph > 0.0f) hit.match_basis += "+relations";
        hit.matched_relations = supporting[item.first];
        if (query.embedding.empty()) {
            std::istringstream terms(lowercase(query.text)); std::string term;
            const auto hay = lowercase(record.content + " " + record.summary);
            while (terms >> term) if (hit.matched_terms.size() < 16 && term.size() <= 128 && hay.find(term) != std::string::npos &&
                    std::find(hit.matched_terms.begin(), hit.matched_terms.end(), term) == hit.matched_terms.end()) hit.matched_terms.push_back(term);
        }
        hit.provenance = "scoped candidate scoring; basis: " + hit.match_basis;
        hits.push_back(std::move(hit));
    }
    std::sort(hits.begin(), hits.end(), [](const auto & a, const auto & b) {
        return a.final_score != b.final_score ? a.final_score > b.final_score : a.memory.id < b.memory.id;
    });
    if (hits.size() > query.limit) hits.resize(query.limit);
    return hits;
}

std::vector<common_memory_hit> common_memory_in_memory_store::search(const common_memory_query & query, std::string & error) {
    if (!opened) { error = "memory store is not open"; return {}; }
    std::vector<common_memory_record> candidates;
    for (const auto & item : records) if (common_memory_scope_matches(item.second, query)) candidates.push_back(item.second);
    return common_memory_search_records(candidates, edges, query, error);
}

bool common_memory_in_memory_store::relate(const std::string & from, const std::string & relation, const std::string & to, float weight, std::string & error) {
    if (!opened) {
        error = "memory store is not open";
        return false;
    }
    if (records.find(from) == records.end() || records.find(to) == records.end()) {
        error = "cannot create relation for unknown memory id";
        return false;
    }
    if (relation.empty()) {
        error = "relation must not be empty";
        return false;
    }
    if (!common_memory_validate_relation(*this, from, relation, to, error)) return false;
    edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const edge & e) {
        return e.from == from && e.relation == relation && e.to == to;
    }), edges.end());
    edges.push_back(edge{from, relation, to, weight, static_cast<int64_t>(std::time(nullptr))});
    std::sort(edges.begin(), edges.end(), [](const edge & a, const edge & b) {
        return std::tie(a.from, a.relation, a.to) < std::tie(b.from, b.relation, b.to);
    });
    error.clear();
    return true;
}

std::vector<common_memory_relation> common_memory_in_memory_store::list_relations(
        const std::string & id, const std::string & relation, bool outgoing,
        const common_memory_query & scope, std::string & error) {
    if (!opened) { error = "memory store is not open"; return {}; }
    std::vector<common_memory_relation> result;
    for (const auto & edge : edges) {
        if ((!relation.empty() && edge.relation != relation) || (outgoing ? edge.from != id : edge.to != id)) continue;
        std::string endpoint_error;
        const auto from = get(edge.from, endpoint_error);
        if (!endpoint_error.empty()) { error = endpoint_error; return {}; }
        const auto to = get(edge.to, endpoint_error);
        if (!endpoint_error.empty()) { error = endpoint_error; return {}; }
        if (!from || !to || !common_memory_scope_matches(*from, scope) || !common_memory_scope_matches(*to, scope)) continue;
        result.push_back({edge.from, edge.relation, edge.to, edge.weight, edge.created_at});
    }
    error.clear();
    return result;
}

bool common_memory_in_memory_store::erase(const std::string & id, std::string & error) {
    if (!opened) {
        error = "memory store is not open";
        return false;
    }
    records.erase(id);
    edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const edge & e) {
        return e.from == id || e.to == id;
    }), edges.end());
    error.clear();
    return true;
}
