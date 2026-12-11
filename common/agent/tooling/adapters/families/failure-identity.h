#pragma once

#include "hash/hash.h"
#include <nlohmann/json.hpp>
#include <regex>
#include <string>

// Comparison identity excludes source positions but preserves the source file,
// diagnostic code, test names and assertion values. It is an evidence signature,
// not a root-cause identifier. Original records remain in retained resources.
inline std::string common_failure_identity(const nlohmann::ordered_json & entry, const std::string & kind) {
    using json = nlohmann::ordered_json;
    auto path = entry.value("path", std::string{});
    for (const auto * prefix : {"/workspace/writable/lifecycle/source/", "/workspace/source/"})
        if (path.rfind(prefix, 0) == 0) { path.erase(0, std::string(prefix).size()); break; }
    auto message = entry.value("message", std::string{});
    // Keep filenames and assertion values; normalize only explicit locations.
    static const std::regex colon_location(R"((\.(?:c|cc|cpp|cxx|h|hpp|rs|cs|fs|vb)):\d+(?::\d+)?)");
    static const std::regex parenthesized_location(R"((\.(?:cs|fs|vb|cpp|h))\(\d+,\d+(?:,\d+,\d+)?\))");
    static const std::regex whitespace(R"(\s+)");
    message = std::regex_replace(message, colon_location, "$1:<position>");
    message = std::regex_replace(message, parenthesized_location, "$1(<position>)");
    message = std::regex_replace(message, whitespace, " ");
    const auto first = message.find_first_not_of(' '), last = message.find_last_not_of(' ');
    message = first == std::string::npos ? std::string{} : message.substr(first, last - first + 1);
    const auto key = json{{"kind", kind}, {"origin", entry.value("origin", "")},
        {"severity", entry.value("severity", "")}, {"code", entry.value("code", json(nullptr))},
        {"path", path}, {"message", message}}.dump();
    return "failure:v1:" + hash_sha256_hex(key.data(), key.size());
}
