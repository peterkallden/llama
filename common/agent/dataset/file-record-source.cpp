#include "file-record-source.h"

#include "hash/hash.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#    ifndef NOMINMAX
#        define NOMINMAX
#    endif
#    include <windows.h>
#else
#    include <sys/stat.h>
#endif

using json = nlohmann::ordered_json;

namespace {
constexpr size_t excerpt_bytes = 2048;
constexpr size_t parse_bytes   = 256 * 1024;

std::string digest(const std::string & s) {
    return hash_sha256_hex(s.data(), s.size());
}

bool path_for(const std::string &     root,
              const std::string &     relative,
              std::filesystem::path & path,
              std::string &           error) {
    std::error_code ec;
    const auto      base = std::filesystem::canonical(std::filesystem::u8path(root), ec);
    if (ec || relative.empty() || std::filesystem::u8path(relative).is_absolute()) {
        error = "file source requires a relative path inside the authorized root";
        return false;
    }
    path           = std::filesystem::canonical(base / std::filesystem::u8path(relative), ec);
    const auto rel = path.lexically_relative(base);
    if (ec || rel.empty() || *rel.begin() == ".." || !std::filesystem::is_regular_file(path, ec)) {
        error = "file source is unavailable or escapes the authorized root";
        return false;
    }
    return true;
}

std::string identity(const std::filesystem::path & path) {
#ifdef _WIN32
    HANDLE h = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return {};
    }
    BY_HANDLE_FILE_INFORMATION info{};
    const bool                 ok = GetFileInformationByHandle(h, &info) != 0;
    CloseHandle(h);
    if (!ok) {
        return {};
    }
    return std::to_string(info.dwVolumeSerialNumber) + ":" + std::to_string(info.nFileIndexHigh) + ":" +
           std::to_string(info.nFileIndexLow);
#else
    struct stat value{};
    if (::stat(path.c_str(), &value) != 0) {
        return {};
    }
    return std::to_string(value.st_dev) + ":" + std::to_string(value.st_ino);
#endif
}

std::string range_hash(std::ifstream & file, uint64_t start, size_t count) {
    if (!count) {
        return digest(std::string{});
    }
    file.clear();
    file.seekg(static_cast<std::streamoff>(start));
    std::string bytes(count, '\0');
    file.read(&bytes[0], static_cast<std::streamsize>(count));
    bytes.resize(static_cast<size_t>(file.gcount()));
    return digest(bytes);
}

bool check_file(const std::string & root, const json & entry, std::filesystem::path & path, std::string & error) {
    if (!path_for(root, entry.at("path").get<std::string>(), path, error)) {
        return false;
    }
    std::error_code ec;
    const auto      size = std::filesystem::file_size(path, ec);
    if (ec || identity(path) != entry.value("identity", std::string{}) || size < entry.at("size").get<uint64_t>()) {
        error = "file identity changed or file was truncated; reopen the source";
        return false;
    }
    const auto write_time = std::filesystem::last_write_time(path, ec).time_since_epoch().count();
    if (ec || (entry.contains("write_time") && size == entry.at("size").get<uint64_t>() &&
               write_time != entry["write_time"].get<decltype(write_time)>())) {
        error = "file contents changed without append; reopen the source";
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    const auto    prefix = entry.at("prefix_bytes").get<size_t>();
    if (!input || range_hash(input, 0, prefix) != entry.at("prefix_hash").get<std::string>()) {
        error = "file prefix changed; reopen the source";
        return false;
    }
    return true;
}

bool begins(const std::string & line, const std::string & s) {
    return line.rfind(s, 0) == 0;
}

bool header_line(const std::string & line) {
    if (line.size() > 10 && std::isdigit(static_cast<unsigned char>(line[0])) && line[4] == '-' && line[7] == '-') {
        return true;
    }
    for (const auto * level : { "INFO", "WARN", "ERROR", "DEBUG", "TRACE", "FATAL", "[INFO", "[WARN", "[ERROR" }) {
        if (begins(line, level)) {
            return true;
        }
    }
    return false;
}

json parse_record_json(const std::string & text) {
    try {
        return json::parse(
            text,
            [](int depth, json::parse_event_t, json &) {
                if (depth > 64) {
                    throw std::runtime_error("record nesting limit");
                }
                return true;
            },
            false);
    } catch (const std::exception &) {
        return json::value_t::discarded;
    }
}

bool continuation(const std::string & line, const std::string & profile) {
    if (line.empty() || line[0] == ' ' || line[0] == '\t') {
        return true;
    }
    if (profile == "java") {
        return begins(line, "Caused by:") || begins(line, "Suppressed:") || begins(line, "...");
    }
    if (profile == "dotnet") {
        return begins(line, "--->") || begins(line, "--- End of") || begins(line, "Stack trace:");
    }
    if (profile == "rust") {
        return begins(line, "stack backtrace:") || begins(line, "note:") || begins(line, "Caused by:") ||
               (!header_line(line) && !(begins(line, "thread ") && line.find("panicked") != std::string::npos));
    }
    return false;
}

std::string lower(std::string s) {
    for (auto & c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool condition(const json & row, const json & p, std::string & error) {
    if (!p.is_object() || !p.value("field", json{}).is_string() || !p.value("operator", json{}).is_string()) {
        error = "invalid record predicate";
        return false;
    }
    const auto value = row.value(p["field"].get<std::string>(), json{});
    const auto other = p.value("value", json{});
    const auto op    = p["operator"].get<std::string>();
    if (op == "is_null") {
        return value.is_null();
    }
    if (op == "not_null") {
        return !value.is_null();
    }
    if (op == "=") {
        return value == other;
    }
    if (op == "!=") {
        return value != other;
    }
    if (value.is_null()) {
        return false;
    }
    if (op == "contains" && value.is_string() && other.is_string()) {
        return lower(value.get<std::string>()).find(lower(other.get<std::string>())) != std::string::npos;
    }
    if (op == "in" && other.is_array()) {
        return std::find(other.begin(), other.end(), value) != other.end();
    }
    if ((value.is_number() && other.is_number()) || (value.is_string() && other.is_string())) {
        if (op == ">") {
            return value > other;
        }
        if (op == ">=") {
            return value >= other;
        }
        if (op == "<") {
            return value < other;
        }
        if (op == "<=") {
            return value <= other;
        }
    }
    error = "unsupported record predicate operator or types: " + op;
    return false;
}

struct record_value {
    json fields = json::object();
    json ref;
    bool match         = false;
    bool provisional   = false;
    bool raw_truncated = false;
};
}  // namespace

common_agent_file_record_source::common_agent_file_record_source(std::string root) : root_(std::move(root)) {}

bool common_agent_file_record_source::open(const json & request, json & source, std::string & error) const {
    error.clear();
    source             = json::object();
    const auto profile = request.value("parser_profile", std::string{});
    if (!std::set<std::string>{ "lines", "jsonl", "java", "dotnet", "rust" }.count(profile)) {
        error = "select an explicit supported parser profile";
        return false;
    }
    const auto paths = request.value("paths", json{});
    if (!paths.is_array() || paths.empty() || paths.size() > 16) {
        error = "file dataset requires 1 to 16 paths";
        return false;
    }
    json                  files = json::array();
    std::set<std::string> unique;
    for (const auto & item : paths) {
        if (!item.is_string() || item.get_ref<const std::string &>().size() > 512 ||
            std::any_of(item.get_ref<const std::string &>().begin(), item.get_ref<const std::string &>().end(),
                        [](unsigned char c) { return c < 32; })) {
            error = "file path must be a string";
            return false;
        }
        std::filesystem::path path;
        if (!path_for(root_, item.get<std::string>(), path, error)) {
            return false;
        }
        if (!unique.insert(path.generic_string()).second) {
            error = "duplicate input file";
            return false;
        }
        std::error_code ec;
        const auto      size = std::filesystem::file_size(path, ec);
        const auto      id   = identity(path);
        if (ec || id.empty()) {
            error = "could not identify selected file";
            return false;
        }
        const auto    prefix = static_cast<size_t>(std::min<uint64_t>(size, 4096));
        std::ifstream input(path, std::ios::binary);
        files.push_back({
            { "path", item },
            { "identity", id },
            { "size", size },
            { "write_time", std::filesystem::last_write_time(path).time_since_epoch().count() },
            { "prefix_bytes", prefix },
            { "prefix_hash", range_hash(input, 0, prefix) }
        });
    }
    source = {
        { "schema",         "file-record-source.v1" },
        { "parser_profile", profile                 },
        { "files",          files                   }
    };
    return true;
}

bool common_agent_file_record_source::query(const json &  source,
                                            const json &  request_input,
                                            const json &  cursor,
                                            json &        result,
                                            json &        next,
                                            std::string & error) const {
    const json request = request_input.is_null() ? json::object() : request_input;
    if (!request.is_object()) {
        error = "query arguments must be an object";
        return false;
    }
    error.clear();
    result = json::object();
    next   = json::object();
    try {
        const auto profile = source.at("parser_profile").get<std::string>();
        for (const auto * key : { "order_by", "distinct", "offset", "materialize", "result_dataset" }) {
            if (request.contains(key) && request[key] != false) {
                error = std::string(key) + " is unsupported for streaming file records";
                return false;
            }
        }
        const auto   window = request.value("window", std::string("head"));
        const size_t limit = request.value("limit", size_t(50)), before = request.value("context_before", size_t(0)),
                     after  = request.value("context_after", size_t(0));
        const size_t budget = request.value("max_scan_bytes", size_t(8 * 1024 * 1024));
        if ((window != "head" && window != "tail") || !limit || limit > 1000 || before > 20 || after > 20 ||
            limit * (before + after + 1) > 4096 || !budget || budget > 64 * 1024 * 1024) {
            error = "invalid streaming query bounds";
            return false;
        }
        const size_t result_limit = request.value("max_result_rows", size_t(10000));
        if (!result_limit || result_limit > 10000) {
            error = "invalid result row budget";
            return false;
        }
        auto predicates = request.value("where", json::array());
        if (request.contains("correlation_field") && !request.contains("correlation_id")) {
            error = "correlation_field requires correlation_id";
            return false;
        }
        if (request.contains("correlation_id")) {
            if (!request["correlation_id"].is_string() || request["correlation_id"].get_ref<const std::string &>().empty() ||
                request["correlation_id"].get_ref<const std::string &>().size() > 512 || !predicates.is_array()) {
                error = "correlation_id must be a non-empty string of at most 512 bytes";
                return false;
            }
            predicates.push_back({{"field",request.value("correlation_field",std::string("message"))},
                {"operator",request.contains("correlation_field") ? "=" : "contains"},
                {"value",request["correlation_id"]}});
        }
        if (!predicates.is_array() || predicates.size() > 16) {
            error = "record filters require bounded canonical predicates";
            return false;
        }
        json semantic = request;
        for (const auto * key : { "cursor", "poll", "max_scan_bytes", "max_scan_rows", "max_result_rows" }) {
            semantic.erase(key);
        }
        const auto signature = digest(source.dump() + semantic.dump());
        json       state     = cursor.is_object() && !cursor.empty() ? cursor :
                                                                       json{
                                                                           { "signature", signature     },
                                                                           { "file",      0             },
                                                                           { "offset",    0             },
                                                                           { "line",      1             },
                                                                           { "ends",      json::array() },
                                                                           { "resume",    json::array() },
                                                                           { "pending",   json::array() }
        };
        if (state.value("signature", std::string{}) != signature) {
            error = "cursor belongs to a different source or query";
            return false;
        }
        const auto & files = source.at("files");
        for (const auto & f : files) {
            std::filesystem::path path;
            if (!check_file(root_, f, path, error)) {
                return false;
            }
        }
        if (!state["ends"].empty()) {
            for (size_t i = 0; i < files.size(); ++i) {
                std::filesystem::path path;
                if (!path_for(root_, files[i]["path"], path, error)) {
                    return false;
                }
                if (std::filesystem::file_size(path) < state["ends"][i].get<uint64_t>()) {
                    error = "file was truncated after the cursor snapshot; reopen the source";
                    return false;
                }
            }
        }
        if (state["ends"].empty()) {
            for (const auto & f : files) {
                std::filesystem::path path;
                path_for(root_, f["path"], path, error);
                state["ends"].push_back(std::filesystem::file_size(path));
                state["resume"].push_back({
                    { "offset", 0 },
                    { "line",   1 }
                });
            }
        }
        if (request.value("poll", false)) {
            if (!state.value("exhausted", false) || !state["pending"].empty()) {
                error = "poll requires an exhausted cursor";
                return false;
            }
            // Revisit every file, including an unclosed final record, in input order.
            state["file"]   = 0;
            state["offset"] = state["resume"][0]["offset"];
            state["line"]   = state["resume"][0]["line"];
            for (size_t i = 0; i < files.size(); ++i) {
                std::filesystem::path path;
                path_for(root_, files[i]["path"], path, error);
                state["ends"][i] = std::filesystem::file_size(path);
            }
            state["exhausted"]   = false;
            state["provisional"] = false;
            state["tail_window"] = json::array();
            json previous        = json::array();
            for (const auto & ref : state.value("history", json::array())) {
                if (ref.value("record_complete", false)) {
                    previous.push_back(ref);
                }
            }
            state["history"] = std::move(previous);
        }
        std::deque<record_value> history, selected;
        json                     ranges = json::array(), rejected = json::array();
        std::set<std::string>    observed_fields;
        size_t                   scanned = 0, scanned_bytes = 0, matches = 0, trailing = 0;
        bool         scan_truncated = false, stop_head = false, provisional = state.value("provisional", false),
                     parser_limit = false;
        const size_t row_budget   = request.value("max_scan_rows", size_t(100000));
        if (!row_budget || row_budget > 100000) {
            error = "invalid record scan row budget";
            return false;
        }
        for (const auto & ref : state.value("history", json::array())) {
            json page;
            if (!record(source, ref, 0, page, error)) {
                return false;
            }
            record_value prior;
            prior.ref    = ref;
            prior.fields = page["fields"];
            history.push_back(std::move(prior));
        }
        if (window == "tail" && state["pending"].empty() && !state.value("exhausted", false)) {
            for (const auto & item : state.value("tail_window", json::array())) {
                record_value prior;
                prior.ref   = item.at("ref");
                prior.match = item.value("match", false);
                selected.push_back(std::move(prior));
            }
        }
        size_t rejected_count = 0;
        auto   reject         = [&](json value) {
            ++rejected_count;
            if (rejected.size() < 8) {
                rejected.push_back(std::move(value));
            }
        };
        trailing           = state.value("trailing", size_t(0));
        const auto started = std::chrono::steady_clock::now();
        auto       accept  = [&](record_value record) {
            ++scanned;
            for (const auto & field : record.fields.items()) {
                observed_fields.insert(field.key());
            }
            record.match = true;
            for (const auto & p : predicates) {
                if (!condition(record.fields, p, error)) {
                    record.match = false;
                    if (!error.empty()) {
                        return;
                    }
                }
            }
            if (record.raw_truncated && !predicates.empty()) {
                parser_limit = true;
                record.match = false;
                reject({
                    { "record_ref", record.ref                                                     },
                    { "reason",     "record_parse_limit; inspect the original record in fragments" }
                });
            }
            const bool primary = record.match && (window == "tail" || matches < limit);
            if (record.match) {
                ++matches;
            }
            if (primary) {
                for (const auto & prior : history) {
                    if (selected.empty() || selected.back().ref != prior.ref) {
                        selected.push_back(prior);
                    }
                }
                selected.push_back(record);
                trailing = after;
            } else if (trailing) {
                selected.push_back(record);
                --trailing;
            }
            history.push_back(record);
            while (history.size() > before) {
                history.pop_front();
            }
            if (window == "tail") {
                while (selected.size() > limit * (before + after + 1)) {
                    selected.pop_front();
                }
            }
            if (window == "head" && matches >= limit && !trailing) {
                stop_head = true;
            }
        };
        if (state["pending"].empty()) {
            for (size_t fi = state["file"].get<size_t>(); fi < files.size(); ++fi) {
                std::filesystem::path path;
                if (!check_file(root_, files[fi], path, error)) {
                    return false;
                }
                std::ifstream input(path, std::ios::binary);
                if (!input) {
                    error = "file read failed";
                    return false;
                }
                uint64_t    pos  = fi == state["file"].get<size_t>() ? state["offset"].get<uint64_t>() :
                                                                       state["resume"][fi]["offset"].get<uint64_t>();
                uint64_t    line = fi == state["file"].get<size_t>() ? state["line"].get<uint64_t>() :
                                                                       state["resume"][fi]["line"].get<uint64_t>();
                const auto  end  = state["ends"][fi].get<uint64_t>();
                const auto  range_start  = pos;
                uint64_t    record_start = pos, record_line = line;
                std::string raw;
                bool        raw_truncated = false;
                uint64_t    record_end = pos, record_end_line = line;
                bool        have             = false;
                bool        file_provisional = false;
                json        partial          = state.value("partial", json::object());
                std::string partial_line;
                uint64_t    partial_begin = pos, partial_line_number = line;
                if (!partial.empty()) {
                    record_start        = partial.at("record_start");
                    record_line         = partial.at("record_line");
                    record_end          = partial.at("record_end");
                    record_end_line     = partial.value("record_end_line", record_line);
                    raw                 = partial.value("raw", std::string{});
                    raw_truncated       = partial.value("raw_truncated", false);
                    have                = partial.value("have", false);
                    partial_line        = partial.value("line_buffer", std::string{});
                    partial_begin       = partial.at("line_start");
                    partial_line_number = partial.at("line_number");
                }
                state.erase("partial");
                uint64_t    interrupted_begin = pos, interrupted_line = line;
                std::string interrupted_text;

                auto flush = [&](bool pending) {
                    if (!have) {
                        return;
                    }
                    record_value value;
                    value.raw_truncated = raw_truncated;
                    value.provisional   = pending;
                    value.fields        = {
                        { "message", raw.substr(0, excerpt_bytes) }
                    };
                    if (profile == "jsonl" && !raw_truncated) {
                        const auto parsed = parse_record_json(raw);
                        if (!parsed.is_object()) {
                            reject({
                                { "file",       files[fi]["path"]     },
                                { "byte_start", record_start          },
                                { "reason",     "invalid_json_record" }
                            });
                            have = false;
                            raw.clear();
                            raw_truncated = false;
                            return;
                        }
                        value.fields = parsed;
                        if (!value.fields.contains("message")) {
                            value.fields["message"] = raw.substr(0, excerpt_bytes);
                        }
                    }
                    // Match complete bounded messages, but publish excerpts and refs.
                    if (profile != "jsonl") {
                        auto message = raw;
                        while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
                            message.pop_back();
                        }
                        value.fields["message"] = std::move(message);
                    }
                    value.ref = {
                        { "file",            fi                    },
                        { "path",            files[fi]["path"]     },
                        { "identity",        files[fi]["identity"] },
                        { "byte_start",      record_start          },
                        { "byte_end",        record_end            },
                        { "line_start",      record_line           },
                        { "line_end",        record_end_line       },
                        { "record_complete", !pending              }
                    };
                    if (!raw_truncated) {
                        value.ref["content_hash"] = digest(raw);
                    }
                    file_provisional            = file_provisional || pending;
                    provisional                 = provisional || pending;
                    value.fields["@file"]       = files[fi]["path"];
                    value.fields["@line"]       = record_line;
                    value.fields["@byte_start"] = record_start;
                    value.fields["@byte_end"]   = record_end;
                    value.fields["@line_end"]   = record_end_line;
                    accept(value);
                    have = false;
                    raw.clear();
                    raw_truncated = false;
                };
                input.seekg(static_cast<std::streamoff>(pos));
                while (pos < end) {
                    if (scanned_bytes >= budget || scanned >= row_budget ||
                        std::chrono::steady_clock::now() - started > std::chrono::seconds(5)) {
                        scan_truncated = true;
                        break;
                    }
                    const auto  begin      = partial_line.empty() ? pos : partial_begin;
                    const auto  first_line = partial_line.empty() ? line : partial_line_number;
                    std::string text       = std::move(partial_line);
                    partial_line.clear();
                    bool newline = false;
                    char c;
                    while (pos < end && scanned_bytes < budget && input.get(c)) {
                        ++pos;
                        ++scanned_bytes;
                        if (text.size() < parse_bytes) {
                            text += c;
                        } else {
                            raw_truncated = true;
                        }
                        if (c == '\n') {
                            newline = true;
                            ++line;
                            break;
                        }
                    }
                    if (!newline && pos < end) {
                        scan_truncated    = true;
                        interrupted_begin = begin;
                        interrupted_line  = first_line;
                        interrupted_text  = std::move(text);
                        break;
                    }
                    std::string clean = text;
                    while (!clean.empty() && (clean.back() == '\n' || clean.back() == '\r')) {
                        clean.pop_back();
                    }
                    const bool multiline = profile != "lines" && profile != "jsonl";
                    if (have && (!multiline || !continuation(clean, profile))) {
                        flush(false);
                        if (!error.empty()) {
                            return false;
                        }
                        if (stop_head) {
                            pos  = begin;
                            line = first_line;
                            break;
                        }
                    }
                    if (!have) {
                        record_start = begin;
                        record_line  = first_line;
                        have         = true;
                    }
                    record_end      = pos;
                    record_end_line = newline ? line - 1 : line;
                    if (raw.size() + text.size() <= parse_bytes) {
                        raw += text;
                    } else {
                        raw_truncated = true;
                    }
                    if (!multiline) {
                        flush(!newline);
                        if (!error.empty()) {
                            return false;
                        }
                        if (stop_head) {
                            break;
                        }
                    }
                }
                if (scan_truncated) {
                    state["partial"] = {
                        { "record_start",    record_start                                       },
                        { "record_line",     record_line                                        },
                        { "record_end",      record_end                                         },
                        { "record_end_line", record_end_line                                    },
                        { "raw",             raw                                                },
                        { "raw_truncated",   raw_truncated                                      },
                        { "have",            have                                               },
                        { "line_buffer",     interrupted_text                                   },
                        { "line_start",      interrupted_text.empty() ? pos : interrupted_begin },
                        { "line_number",     interrupted_text.empty() ? line : interrupted_line }
                    };
                } else if (have) {
                    const bool multi = profile != "lines" && profile != "jsonl";
                    flush(pos == end && multi);
                }
                ranges.push_back({
                    { "file",       files[fi]["path"] },
                    { "byte_start", range_start       },
                    { "byte_end",   pos               }
                });
                state["last_file"]   = fi;
                state["last_offset"] = file_provisional ? record_start : pos;
                state["last_line"]   = file_provisional ? record_line : line;
                state["resume"][fi]  = {
                    { "offset", state["last_offset"] },
                    { "line",   state["last_line"]   }
                };
                state["file"]   = fi;
                state["offset"] = pos;
                state["line"]   = line;
                if (!error.empty()) {
                    return false;
                }
                if (scan_truncated || stop_head) {
                    break;
                }
                state["file"]   = fi + 1;
                state["offset"] = 0;
                state["line"]   = 1;
            }
        }
        if (scanned && !parser_limit) {
            for (const auto & predicate : predicates) {
                if (!observed_fields.count(predicate.at("field").get<std::string>())) {
                    error =
                        "filter field was not observed in the scanned records; inspect the schema or a broader sample";
                    return false;
                }
            }
        }
        // Tail retains the last N matches and their context, in source order.
        if (window == "tail") {
            size_t count = 0;
            for (auto i = selected.rbegin(); i != selected.rend(); ++i) {
                if (i->match) {
                    ++count;
                }
            }
            while (count > limit && !selected.empty()) {
                if (selected.front().match) {
                    --count;
                }
                selected.pop_front();
            }
        }
        if (window == "tail" && state["pending"].empty()) {
            state["tail_window"] = json::array();
            std::set<std::string> retained;
            for (const auto & item : selected) {
                if (retained.insert(item.ref.dump()).second) {
                    state["tail_window"].push_back({
                        { "ref",   item.ref   },
                        { "match", item.match }
                    });
                }
            }
        }
        std::set<std::string> dedup;
        json                  positions = state["pending"];
        for (const auto & item : selected) {
            if (dedup.insert(item.ref.dump()).second) {
                positions.push_back(item.ref);
            }
        }
        json   rows    = json::array();
        size_t used    = 0;
        json   pending = json::array();
        for (size_t i = 0; i < positions.size(); ++i) {
            json page;
            if (!record(source, positions[i], 0, page, error)) {
                return false;
            }
            json   row                       = json::object();
            bool   field_projection_complete = true;
            size_t field_count               = 0;
            for (const auto & field : page["fields"].items()) {
                if (field.key().size() > 128 || field_count++ >= 32) {
                    field_projection_complete = false;
                    continue;
                }
                auto value = field.value();
                if (value.is_string() && value.get_ref<const std::string &>().size() > 256) {
                    auto text = value.get<std::string>();
                    text.resize(256);
                    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xc0) == 0x80) {
                        text.pop_back();
                    }
                    if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xc0) {
                        text.pop_back();
                    }
                    value                     = text;
                    field_projection_complete = false;
                } else if (value.dump().size() > 1024) {
                    value                     = nullptr;
                    field_projection_complete = false;
                }
                row[field.key()] = std::move(value);
            }
            row["field_projection_complete"] = field_projection_complete;
            row["record_ref"]                = positions[i];
            row["source_record_complete"]    = positions[i]["record_complete"];
            row["record_complete"]           = page["record_complete"].get<bool>() && field_projection_complete;
            row["text_complete"]             = row["record_complete"];
            const auto projection            = request.value("select", json::array());
            if (!projection.empty()) {
                json filtered = json::object();
                for (const auto & col : projection) {
                    if (!col.is_string() || !row.contains(col.get<std::string>())) {
                        error = "unknown selected record field";
                        return false;
                    }
                    filtered[col.get<std::string>()] = row[col.get<std::string>()];
                }
                for (const auto * key : { "record_ref", "record_complete", "source_record_complete", "text_complete",
                                          "field_projection_complete" }) {
                    filtered[key] = row[key];
                }
                row = std::move(filtered);
            }
            if (rows.size() >= result_limit || used + row.dump().size() > 24 * 1024) {
                for (size_t j = i; j < positions.size(); ++j) {
                    pending.push_back(positions[j]);
                }
                break;
            }
            used += row.dump().size();
            rows.push_back(std::move(row));
        }
        state["provisional"] = provisional;
        state["history"]     = json::array();
        for (const auto & prior : history) {
            state["history"].push_back(prior.ref);
        }
        state["trailing"] = trailing;
        auto coverage     = state.value("coverage_ranges", json::array());
        for (const auto & range : ranges) {
            auto found = std::find_if(coverage.begin(), coverage.end(),
                                      [&](const auto & item) { return item["file"] == range["file"]; });
            if (found == coverage.end()) {
                coverage.push_back(range);
            } else {
                (*found)["byte_end"] = range["byte_end"];
            }
        }
        state["coverage_ranges"] = coverage;
        const bool exhausted     = state["file"].get<size_t>() >= files.size();
        state["exhausted"]       = exhausted;
        state["pending"]         = pending;
        next                     = state;
        std::vector<std::string> columns;
        for (const auto & row : rows) {
            for (const auto & f : row.items()) {
                if (std::find(columns.begin(), columns.end(), f.key()) == columns.end()) {
                    columns.push_back(f.key());
                }
            }
        }
        json positional = json::array();
        for (const auto & row : rows) {
            json cells = json::array();
            for (const auto & col : columns) {
                cells.push_back(row.value(col, json{}));
            }
            positional.push_back(std::move(cells));
        }
        result = {
            { "dataset", request.value("dataset", std::string{}) },
            { "columns", columns },
            { "rows", positional },
            { "row_count", rows.size() },
            { "scanned_rows", scanned },
            { "scanned_bytes", scanned_bytes },
            { "ranges", ranges },
            { "coverage_ranges", coverage },
            { "rejected", rejected },
            { "rejected_count", rejected_count },
            { "rejections_truncated", rejected_count > rejected.size() },
            { "complete", exhausted && !scan_truncated && !parser_limit && pending.empty() && !provisional },
            { "scan_truncated", scan_truncated || parser_limit },
            { "result_truncated", !pending.empty() },
            { "exhausted", exhausted },
            { "provisional", provisional },
            { "stop_reason", parser_limit     ? "record_parse_limit" :
                             scan_truncated   ? "scan_budget" :
                             !pending.empty() ? "result_budget" :
                             stop_head        ? "head_limit" :
                             provisional      ? "open_record" :
                                                "snapshot_end" },
            { "ordering", "input_file_order_then_record_order" }
        };
        if (window == "tail" && (scan_truncated || parser_limit)) {
            result["limitation"] = "Tail covers only the scanned intervals, not the entire source.";
        }
        return true;
    } catch (const std::exception & exception) {
        error = std::string("invalid file source query: ") + exception.what();
        return false;
    }
}

bool common_agent_file_record_source::record(const json &  source,
                                             const json &  reference,
                                             size_t        offset,
                                             json &        result,
                                             std::string & error) const {
    try {
        const auto index = reference.at("file").get<size_t>();
        if (index >= source.at("files").size()) {
            error = "record source index is invalid";
            return false;
        }
        const auto &          entry = source["files"][index];
        std::filesystem::path path;
        if (!check_file(root_, entry, path, error)) {
            return false;
        }
        const uint64_t begin = reference.at("byte_start").get<uint64_t>(),
                       end   = reference.at("byte_end").get<uint64_t>();
        if (reference.at("identity") != entry.at("identity") || end < begin || offset > end - begin ||
            end > std::filesystem::file_size(path)) {
            error = "record reference is stale or out of bounds";
            return false;
        }
        std::ifstream input(path, std::ios::binary);
        if (reference.contains("content_hash")) {
            if (end - begin > parse_bytes || range_hash(input, begin, static_cast<size_t>(end - begin)) !=
                                                 reference["content_hash"].get<std::string>()) {
                error = "record bytes changed since observation; query again";
                return false;
            }
        }
        const auto length = static_cast<size_t>(std::min<uint64_t>(16384, end - begin - offset));
        input.seekg(static_cast<std::streamoff>(begin + offset));
        std::string text(length, '\0');
        if (length) {
            input.read(&text[0], static_cast<std::streamsize>(length));
        }
        if (static_cast<size_t>(input.gcount()) != length) {
            error = "record read failed";
            return false;
        }
        // Do not split UTF-8 continuation bytes across returned fragments.
        if (offset + text.size() < end - begin) {
            char next_byte = 0;
            input.get(next_byte);
            if ((static_cast<unsigned char>(next_byte) & 0xc0) == 0x80) {
                while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xc0) == 0x80) {
                    text.pop_back();
                }
                if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xc0) {
                    text.pop_back();
                }
            }
        }
        while (json(text).dump().size() > 32768 && text.size() > 4096) {
            text.resize(text.size() - 4096);
            while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xc0) == 0x80) {
                text.pop_back();
            }
            if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xc0) {
                text.pop_back();
            }
        }
        result = {
            { "text",            text                                },
            { "record_complete", offset + text.size() == end - begin },
            { "next_offset",     offset + text.size()                },
            { "record_ref",      reference                           },
            { "fragment_hash",   digest(text)                        }
        };
        auto message = text;
        if (offset + text.size() == end - begin) {
            while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
                message.pop_back();
            }
        }
        json fields = {
            { "message", message },
            { "@file", entry["path"] },
            { "@line", reference.value("line_start", uint64_t(1)) }
        };
        if (source["parser_profile"] == "jsonl" && end - begin <= parse_bytes) {
            input.clear();
            input.seekg(static_cast<std::streamoff>(begin));
            std::string raw(static_cast<size_t>(end - begin), '\0');
            input.read(&raw[0], static_cast<std::streamsize>(raw.size()));
            const auto parsed = parse_record_json(raw);
            if (parsed.is_object()) {
                fields          = parsed;
                fields["@file"] = entry["path"];
                fields["@line"] = reference.value("line_start", uint64_t(1));
                if (!fields.contains("message")) {
                    fields["message"] = text;
                }
            }
        }
        fields["@byte_start"] = begin;
        fields["@byte_end"]   = end;
        fields["@line_end"]   = reference.value("line_end", uint64_t(1));
        result["range"]       = {
            { "path", entry["path"] },
            { "byte_start", begin },
            { "byte_end", end },
            { "line_start", reference.value("line_start", uint64_t(1)) },
            { "line_end", reference.value("line_end", uint64_t(1)) }
        };
        result["source_record_complete"] = reference.value("record_complete", false);
        result["fields"]                 = std::move(fields);
        return true;
    } catch (const std::exception & exception) {
        error = std::string("invalid record reference: ") + exception.what();
        return false;
    }
}

bool common_agent_file_record_source::execute(const common_agent_dataset_descriptor & descriptor,
                                              const std::string &                     operation,
                                              const std::string &                     request,
                                              const common_agent_scope &,
                                              bool,
                                              std::string & output,
                                              std::string & error) {
    if (operation != "data.query") {
        error = "streaming files support data.query; materialize a bounded complete result for analysis";
        return false;
    }
    json       result, next;
    const auto args = json::parse(request, nullptr, false);
    if (!query(json::parse(descriptor.ref.source_request_json), args, args.value("cursor_state", json::object()),
               result, next, error)) {
        return false;
    }
    result["cursor_state"] = next;
    output                 = result.dump();
    return true;
}
