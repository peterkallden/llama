#pragma once

#include <algorithm>
#include <cctype>
#include <numeric>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// Bounded lexical suggestions over observed values. This does not establish
// semantic equivalence, change the original query, or fabricate rows.
inline nlohmann::ordered_json common_agent_match_sample_rows(
        const nlohmann::ordered_json & result, const std::string & field,
        const std::string & text, bool fuzzy, size_t limit) {
    using json = nlohmann::ordered_json;
    auto lower = [](std::string value) {
        std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c) { return std::tolower(c); });
        return value;
    };
    auto words = [&](const std::string & value) {
        std::vector<std::string> tokens;
        std::string token;
        for (unsigned char c : lower(value)) {
            if (std::isalnum(c)) token += char(c);
            else if (!token.empty()) { tokens.push_back(token); token.clear(); }
            if (tokens.size() >= 16) break;
        }
        if (!token.empty() && tokens.size() < 16) tokens.push_back(token);
        return tokens;
    };
    const auto query = lower(text);
    const auto query_words = words(text);
    const auto columns = result.value("columns",json::array());
    const auto column = std::find(columns.begin(),columns.end(),json(field));
    const auto index = size_t(std::distance(columns.begin(),column));
    struct match { size_t score; json row; };
    std::vector<match> matches;
    for (const auto & row : result.value("rows",json::array())) {
        const json * value = nullptr;
        if (row.is_object() && row.contains(field)) value = &row[field];
        else if (row.is_array() && column != columns.end() && index < row.size()) value = &row[index];
        if (!value || !value->is_string()) continue;
        const auto candidate = lower(value->get<std::string>());
        if (!fuzzy) {
            if (candidate.find(query) != std::string::npos) matches.push_back({0,row});
            continue;
        }
        if (query_words.empty()) continue;
        const auto candidate_words = words(candidate.substr(0,1024));
        size_t score = 0;
        bool accepted = true;
        for (const auto & target : query_words) {
            if (target.size() > 64) { accepted = false; break; }
            size_t best = 65;
            for (const auto & token : candidate_words) {
                if (token.size() > 64) continue;
                std::vector<size_t> previous(token.size()+1), current(token.size()+1);
                std::iota(previous.begin(),previous.end(),0);
                for (size_t i=0;i<target.size();++i) {
                    current[0]=i+1;
                    for (size_t j=0;j<token.size();++j)
                        current[j+1]=std::min({current[j]+1,previous[j+1]+1,previous[j]+size_t(target[i]!=token[j])});
                    previous.swap(current);
                }
                best=std::min(best,previous.back());
            }
            if (best > std::min<size_t>(2,target.size()/4)) { accepted=false; break; }
            score += best;
        }
        if (accepted) matches.push_back({score,row});
    }
    std::stable_sort(matches.begin(),matches.end(),[](const auto & a,const auto & b) { return a.score < b.score; });
    json rows=json::array();
    for (const auto & match : matches) { if (rows.size()==limit) break; rows.push_back(match.row); }
    return rows;
}
