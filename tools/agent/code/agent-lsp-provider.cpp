#include "agent-lsp-provider.h"
#include "agent-code-syntax.h"
#include "hash/hash.h"
#include "agent-lsp-projection.h"
#include "agent/tooling/adapters/support/source-context.h"

#include <algorithm>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <system_error>
#include <utility>
#include <chrono>

namespace {
using json = agent_lsp_json;

common_tool_execution_result provider_error(const std::string & code, const std::string & detail) {
    if (detail == "LSP operation unsupported") return common_tool_execution_result::failure("tool.code.unsupported_feature",
        common_tool_failure_class::execution, false, "The language server does not support this operation.");
    if (detail.find(" request timed out") != std::string::npos) {
        return common_tool_execution_result::failure(detail == "clangd request timed out" ? "tool.code.clangd_timeout" : "tool.code.semantic_timeout",
            common_tool_failure_class::timeout, true, "Language-server semantic code analysis timed out.", detail);
    }
    return common_tool_execution_result::failure(code, common_tool_failure_class::execution, false, "Language-server semantic code analysis is unavailable.", detail);
}

common_tool_execution_result unsupported_language() {
    return common_tool_execution_result::failure("tool.code.unsupported_language",
        common_tool_failure_class::execution, false,
        "Language-server semantic analysis does not support this file language. Use a language-specific provider or explicitly labeled text search.");
}

size_t utf16_units(const std::string & utf8, size_t byte_count) {
    size_t units = 0;
    for (size_t i = 0; i < byte_count;) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        size_t width = lead < 0x80 ? 1 : (lead & 0xe0) == 0xc0 ? 2 : (lead & 0xf0) == 0xe0 ? 3 : (lead & 0xf8) == 0xf0 ? 4 : 1;
        if (i + width > byte_count) width = 1;
        units += width == 4 ? 2 : 1;
        i += width;
    }
    return units;
}

bool valid_arguments(const json & args, int limit) {
    if (!args.is_object() || !args.contains("symbol") || !args["symbol"].is_string() ||
            args["symbol"].get_ref<const std::string &>().empty() ||
            args["symbol"].get_ref<const std::string &>().size() > 256) return false;
    for (const auto * key : {"definition_path", "path_hint"})
        if (args.contains(key) && (!args[key].is_string() ||
                args[key].get_ref<const std::string &>().size() > 512 ||
                args[key].get_ref<const std::string &>().find('\0') != std::string::npos)) return false;
    for (const auto * key : {"definition_line", "definition_column", "line", "column", "max_results"})
        if (args.contains(key) && (!args[key].is_number_integer() || args[key] < 1 ||
                args[key] > (std::string(key) == "max_results" ? limit : 1000000))) return false;
    if (args.contains("include_declarations") && !args["include_declarations"].is_boolean()) return false;
    if (args.contains("include_context") && !args["include_context"].is_boolean()) return false;
    return !args.contains("direction") || (args["direction"].is_string() &&
        (args["direction"] == "callers" || args["direction"] == "callees" || args["direction"] == "both"));
}

common_tool_execution_result unsupported_feature(const json & response) {
    return common_tool_execution_result::failure("tool.code.unsupported_feature", common_tool_failure_class::execution, false,
        "The language server does not support this operation.", response.value("error", json::object()).dump());
}

bool result_array(const json & response, json & result) {
    if (!response.is_object() || !response.contains("result")) return false;
    result = response["result"].is_null() ? json::array() : response["result"];
    return result.is_array();
}

json coverage(bool truncated, bool incomplete) {
    json limitations = json::array();
    limitations.push_back("Project-wide language-server index coverage is unknown; results may omit symbols and relationships.");
    if (incomplete) limitations.push_back("Some provider entries were invalid or outside the authorized repository.");
    if (truncated) limitations.push_back("The configured result limit was reached.");
    return {{"complete", false}, {"truncated", truncated}, {"limitations", limitations}};
}


}

agent_lsp_code_provider::agent_lsp_code_provider(agent_lsp_session_config config)
    : backend_(config.backend), project_(std::move(config)),
      session_(std::make_unique<agent_lsp_session>(project_.config())),
      file_watch_service_(project_.config().file_watch_service ? project_.config().file_watch_service
          : std::make_shared<agent_project_file_watch_service>()),
      repository_root_(project_.config().repository_root) {}

std::vector<std::string> agent_lsp_code_provider::supported_file_extensions() const { return project_.supported_file_extensions(); }
std::string agent_lsp_code_provider::language_id(const std::filesystem::path & path) const { return project_.language_id(path); }

agent_lsp_code_provider::~agent_lsp_code_provider() {
    if (watch_subscription_id_) file_watch_service_->unsubscribe(watch_subscription_id_);
}

agent_lsp_json agent_lsp_code_provider::status_snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string watch_error;
    const bool watching = ensure_watcher(watch_error);
    auto status = session_->status_snapshot();
    status["backend"] = backend_;
    status["supported_file_extensions"] = supported_file_extensions();
    const auto latest = watching ? file_watch_service_->latest_generation(watch_subscription_id_) : 0;
    const auto delivered = watching ? file_watch_service_->delivered_generation(watch_subscription_id_) : 0;
    status["project_index_requested"] = project_index_started_.load() && status.value("session", std::string{}) == "initialized";
    status["file_watcher"] = {{"active", watching},
        {"backend", watching ? file_watch_service_->backend(watch_subscription_id_) : "unavailable"},
        {"needs_reconciliation", watcher_reconciliation_required_.load() ||
            (watch_subscription_id_ && file_watch_service_->needs_reconciliation(watch_subscription_id_))},
        {"latest_change_generation", latest},
        {"delivered_change_generation", delivered},
        {"delivery_pending", latest > delivered},
        {"error", !watcher_error_.empty() ? json(watcher_error_) : watching ? json(nullptr) : json(watch_error)}};
    status["compile_commands_source"] = project_.config().compile_commands_source.empty() ? json(nullptr) : json(project_.config().compile_commands_source);
    status["compile_commands_destination"] = project_.config().compile_commands_destination.empty()
        ? (project_.config().compile_commands_dir.empty() ? json(nullptr) : json(project_.config().compile_commands_dir)) : json(project_.config().compile_commands_destination);
    status["index_coverage"] = "unknown";
    status["compile_commands_may_be_stale"] = project_metadata_may_be_stale_.load();
    status["compile_commands_sync_error"] = project_metadata_error_.empty() ? json(nullptr) : json(project_metadata_error_);
    return status;
}

bool agent_lsp_code_provider::ensure_watcher(std::string & error) {
    if (watch_subscription_id_) { error.clear(); return true; }
    auto config = project_.watch_config();
    if (!file_watch_service_->subscribe(config, [this](const auto & changes) { return on_file_changes(changes); },
            watch_subscription_id_, error)) return false;
    watcher_reconciliation_required_ = false;
    return true;
}

bool agent_lsp_code_provider::on_file_changes(const std::vector<agent_project_file_change> & changes) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (changes.empty()) return true;
    latest_change_generation_ = changes.back().generation;
    bool rescan = false;
    bool database_event = false;
    for (const auto & change : changes)
        if (change.kind == agent_project_file_change_kind::rescan_required) rescan = true;
        else {
            if (project_.requires_restart(change)) rescan = true;
            if (project_.invalidates_metadata(change)) project_metadata_may_be_stale_ = true;
            if (project_.metadata_changed(change)) database_event = true;
        }
    std::string error;
    if (rescan) {
        watcher_reconciliation_required_ = true;
        session_->stop_for_refresh();
        project_index_started_ = false;
        return false;
    } else if (!session_->apply_file_changes(changes, error)) {
        watcher_error_ = std::move(error);
        watcher_reconciliation_required_ = true;
        session_->stop_for_refresh();
        project_index_started_ = false;
        return false;
    }
    if (database_event && !rescan) {
        bool changed = false;
        if (!update_project_metadata(changed, error)) {
            project_metadata_error_ = error;
            project_metadata_may_be_stale_ = true;
        } else if (changed) {
            project_metadata_error_.clear();
            project_metadata_may_be_stale_ = false;
            session_->stop_for_refresh();
            project_index_started_ = false;
        }
    }
    delivered_change_generation_ = latest_change_generation_.load();
    return true;
}

bool agent_lsp_code_provider::update_project_metadata(bool & changed, std::string & error) {
    return project_.update_metadata(changed, error);
}

bool agent_lsp_code_provider::synchronize_project_metadata(std::string & error) {
    bool changed = false;
    if (!update_project_metadata(changed, error)) {
        project_metadata_error_ = error;
        project_metadata_may_be_stale_ = true;
        if (!project_.has_valid_cached_metadata()) return false;
        error.clear();
        return true;
    }
    project_metadata_error_.clear();
    if (changed) {
        if (session_->initialized()) session_->stop_for_refresh();
        project_index_started_ = false;
    }
    return true;
}

bool agent_lsp_code_provider::wait_for_changes(std::unique_lock<std::mutex> & lock) {
    const auto id = watch_subscription_id_;
    lock.unlock(); // The consumer callback needs the provider lock to apply changes.
    const bool ready = file_watch_service_->wait_for_delivery(id, std::chrono::milliseconds(1000));
    lock.lock();
    return ready && !file_watch_service_->needs_reconciliation(id) &&
        file_watch_service_->delivered_generation(id) >= file_watch_service_->latest_generation(id);
}

common_tool_execution_result agent_lsp_code_provider::refresh() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string error;
    if (!ensure_watcher(error)) return provider_error("tool.code.refresh.unavailable", error);
    bool database_changed = false;
    if (!update_project_metadata(database_changed, error)) {
        project_metadata_error_ = error;
        project_metadata_may_be_stale_ = true;
        return provider_error("tool.code.refresh.database_invalid", error);
    }
    project_metadata_error_.clear();
    if (database_changed) project_metadata_may_be_stale_ = false;
    session_->stop_for_refresh();
    project_index_started_ = false;
    if (!file_watch_service_->reconcile(watch_subscription_id_, error)) return provider_error("tool.code.refresh.unavailable", error);
    watcher_reconciliation_required_ = false;
    watcher_error_.clear();
    const bool reconciliation_needed = file_watch_service_->needs_reconciliation(watch_subscription_id_);
    const auto output = json{{"refreshed", true}, {"backend", backend_}, {"restart_on_next_query", true}, {"clangd_restart_on_next_query", backend_ == "clangd"},
        {"compile_commands_changed", database_changed}, {"index_coverage", "unknown"},
        {"reconciliation_scheduled", true},
        {"watcher_backend", file_watch_service_->backend(watch_subscription_id_)},
        {"reconciliation_required", reconciliation_needed},
        {"message", reconciliation_needed
            ? "The language server will reinitialize; the watcher remains degraded and requires reconciliation."
            : "File reconciliation was scheduled; the language server will reinitialize on the next semantic query."}};
    return common_tool_execution_result::success(output.dump());
}

bool agent_lsp_code_provider::start_project_index(std::string & error) {
    if (repository_root_.empty()) { error = "Language-server project indexing requires a repository root"; return false; }
    if (!ensure_watcher(error)) { watcher_error_ = error; return false; }
    if (!synchronize_project_metadata(error)) { watcher_error_ = error; return false; }
    if (project_index_started_ && session_->initialized()) return true;
    project_index_started_ = false;
    const auto seed = project_.index_seed();
    if (seed && session_->open_document(agent_lsp_file_uri(seed->path), seed->language, seed->text, error))
        project_index_started_ = true;
    return true;
}

common_tool_execution_result agent_lsp_code_provider::symbol(const std::string & arguments_json) {
    std::unique_lock<std::mutex> lock(mutex_);
    std::string watch_error;
    if (!ensure_watcher(watch_error)) return provider_error("tool.diagnostics.symbol.provider_unavailable", watch_error);
    if (!wait_for_changes(lock)) return common_tool_execution_result::failure("tool.code.changes_pending", common_tool_failure_class::execution, true,
        "File changes are still being applied or require code.refresh; retry after reconciliation.");
    const auto arguments = json::parse(arguments_json, nullptr, false);
    if (!valid_arguments(arguments, 64)) return common_tool_execution_result::failure("tool.diagnostics.symbol.invalid_arguments", common_tool_failure_class::validation, false, "Symbol arguments are invalid.");
    if (!synchronize_project_metadata(watch_error)) return provider_error("tool.diagnostics.symbol.provider_unavailable", watch_error);
    return workspace_symbol(arguments);
}

common_tool_execution_result agent_lsp_code_provider::workspace_symbol(const json & arguments) {
    json response, hinted_symbols = nullptr;
    std::string error;
    std::filesystem::path hint;
    if (arguments.contains("path_hint") &&
            !agent_lsp_repository_path(repository_root_, arguments["path_hint"].get<std::string>(), hint, error))
        return common_tool_execution_result::failure("tool.diagnostics.symbol.invalid_arguments",
            common_tool_failure_class::validation, false, "Symbol path is outside the repository.", error);
    if (hint.empty() && !start_project_index(error))
        return provider_error("tool.diagnostics.symbol.provider_unavailable", error);
    std::error_code fs_error;
    if (!hint.empty() && std::filesystem::is_regular_file(hint, fs_error) && !fs_error) {
        if (language_id(hint).empty()) return unsupported_language();
        constexpr size_t source_limit = 4 * 1024 * 1024;
        std::ifstream input(hint, std::ios::binary);
        if (!input) return provider_error("tool.diagnostics.symbol.provider_unavailable", "could not open the hinted source file");
        std::string source(source_limit + 1, '\0');
        input.read(&source[0], source.size());
        source.resize(static_cast<size_t>(input.gcount()));
        if (input.bad() || source.size() > source_limit)
            return provider_error("tool.diagnostics.symbol.provider_unavailable", "hinted source read failed or exceeded its byte limit");
        const auto uri = agent_lsp_file_uri(hint);
        if (!session_->open_document(uri, language_id(hint), source, error))
            return provider_error("tool.diagnostics.symbol.provider_unavailable", error);
        json parsed;
        if (!session_->request("textDocument/documentSymbol", {{"textDocument", {{"uri", uri}}}}, parsed, error))
            return provider_error("tool.diagnostics.symbol.provider_unavailable", error);
        if (!result_array(parsed, hinted_symbols)) hinted_symbols = nullptr;
    }
    if (!session_->request("workspace/symbol", {{"query", arguments["symbol"]}}, response, error)) return provider_error("tool.diagnostics.symbol.provider_unavailable", error);
    json definitions = json::array(), result;
    if (response.contains("error") && response["error"].value("code", 0) == -32601) {
        if (!hinted_symbols.is_array()) return unsupported_feature(response);
        response = {{"result", json::array()}};
    }
    if (!result_array(response, result)) return provider_error("tool.diagnostics.symbol.invalid_result", "language server returned an invalid symbol result");
    // A workspace index miss is not evidence that a known document has no
    // symbol. Request its current AST once and use document symbols directly;
    // this also acts as a bounded parse barrier without restarting clangd.
    json local_definitions = json::array();
    if (!hint.empty() && std::filesystem::is_regular_file(hint, fs_error) && !fs_error) {
        const auto uri = agent_lsp_file_uri(hint);
        json document_symbols = hinted_symbols;
        if (!document_symbols.is_array()) {
            json document_response;
            if (!session_->request("textDocument/documentSymbol", {{"textDocument", {{"uri", uri}}}}, document_response, error))
                return provider_error("tool.diagnostics.symbol.provider_unavailable", error);
            if (!result_array(document_response, document_symbols))
                return provider_error("tool.diagnostics.symbol.invalid_result", "language server returned invalid document symbols");
        }
        const auto query = arguments["symbol"].get<std::string>();
        auto collect = [&](auto && self, const json & symbols, const std::string & container) -> void {
            for (const auto & item : symbols) {
                if (!item.is_object()) continue;
                const auto previous_size = local_definitions.size();
                if (item.contains("name") && item["name"].is_string() &&
                    item["name"].get<std::string>().find(query) != std::string::npos) {
                    if (item.contains("location")) local_definitions.push_back(item);
                    else if (item.contains("selectionRange")) local_definitions.push_back({
                        {"name", item["name"]}, {"kind", item.value("kind", 12)},
                        {"location", {{"uri", uri}, {"range", item["selectionRange"]}}}});
                    if (local_definitions.size() > previous_size && local_definitions.back().value("name", std::string{}) == item["name"]) {
                        if (!container.empty()) local_definitions.back()["containerName"] = container;
                        if (item.contains("detail") && item["detail"].is_string()) local_definitions.back()["detail"] = item["detail"];
                    }
                }
                const auto name = item.contains("name") && item["name"].is_string() ? item["name"].get<std::string>() : std::string{};
                const auto next = container.empty() ? name : container + "::" + name;
                if (item.contains("children") && item["children"].is_array() && next.size() <= 1024) self(self, item["children"], next);
            }
        };
        collect(collect, document_symbols, "");
    }
    if (result.empty()) result = local_definitions;
    const auto limit = std::min<size_t>(arguments.value("max_results", 64), 64);
    bool incomplete = false;
    size_t declaration_queries = 0;
    for (const auto & item : result) {
        if (definitions.size() >= limit) break;
        json definition;
        if (!item.is_object() || !item.contains("location") ||
                !agent_lsp_project_location(item["location"], repository_root_, definition, error)) {
            incomplete = true; continue;
        }
        if (language_id(std::filesystem::u8path(definition["path"].get<std::string>())).empty()) { incomplete = true; continue; }
        if (!hint.empty()) {
            std::filesystem::path candidate;
            if (!agent_lsp_repository_path(repository_root_, definition["path"].get<std::string>(), candidate, error)) {
                incomplete = true; continue;
            }
            const auto relative = candidate.lexically_relative(hint);
            if (relative.is_absolute() || (!relative.empty() && *relative.begin() == "..")) continue;
        }
        if (item.contains("name") && item["name"].is_string()) definition["name"] = item["name"];
        if (item.contains("kind") && item["kind"].is_number_integer()) definition["kind"] = item["kind"];
        for (const auto * field : {"containerName", "detail"})
            if (item.contains(field) && item[field].is_string() && item[field].get_ref<const std::string &>().size() <= 1024)
                definition[std::string(field) == "containerName" ? "container_name" : field] = item[field];
        for (const auto & local : local_definitions) {
            json position;
            if (!local.contains("location") || !agent_lsp_project_location(local["location"], repository_root_, position, error) ||
                    position["path"] != definition["path"] || position["line"] != definition["line"] || position["column"] != definition["column"]) continue;
            for (const auto * field : {"containerName", "detail"})
                if (local.contains(field) && local[field].is_string() && local[field].get_ref<const std::string &>().size() <= 1024)
                    definition[std::string(field) == "containerName" ? "container_name" : field] = local[field];
            break;
        }
        if (hinted_symbols.is_array() && (definition.value("kind", 0) == 6 || definition.value("kind", 0) == 9 || definition.value("kind", 0) == 12)) {
            const auto function = agent_lsp_enclosing_function(hinted_symbols,
                definition["line"].get<int64_t>() - 1, definition["column"].get<int64_t>() - 1,
                definition["uri"].get<std::string>(), repository_root_, backend_);
            if (function.is_object() && function.contains("function_extent")) definition["function_extent"] = function["function_extent"];
        }
        // Declaration lookup is opt-in and does not broaden the repository boundary.
        if (arguments.value("include_declarations", false)) {
            definition["declarations"] = json::array();
            definition["declaration_status"] = "not_queried_limit";
            if (declaration_queries++ < 4) {
                json declarations;
                if (!session_->request("textDocument/declaration", {
                        {"textDocument", {{"uri", definition["uri"]}}},
                        {"position", {{"line", definition["line"].get<int64_t>() - 1}, {"character", definition["column"].get<int64_t>() - 1}}}}, declarations, error) ||
                        !declarations.contains("result")) definition["declaration_status"] = "unavailable";
                else {
                    auto locations = declarations["result"];
                    if (locations.is_null()) locations = json::array();
                    else if (locations.is_object()) locations = json::array({locations});
                    bool partial = !locations.is_array() || locations.size() > 4;
                    std::set<std::string> seen_declarations;
                    if (locations.is_array()) for (size_t i = 0; i < std::min<size_t>(4, locations.size()); ++i) {
                        json projected;
                        if (!agent_lsp_project_location(locations[i], repository_root_, projected, error)) { partial = true; continue; }
                        if (seen_declarations.insert(projected.dump()).second) definition["declarations"].push_back(std::move(projected));
                    }
                    definition["declaration_status"] = partial ? "partial" : definition["declarations"].empty() ? "none" : "observed";
                }
            }
        }
        definitions.push_back(std::move(definition));
    }
    auto output = coverage(result.size() > definitions.size() && definitions.size() >= limit, incomplete);
    output.update({{"backend", backend_}, {"semantic", true}, {"symbol", arguments["symbol"]},
        {"definitions", definitions}, {"count", definitions.size()}});
    return common_tool_execution_result::success(output.dump());
}

bool agent_lsp_code_provider::resolve_location(const json & arguments, source_location & location, std::string & error) {
    if (repository_root_.empty()) { error = "semantic source requires a host repository"; return false; }
    std::filesystem::path requested;
    int line = 0;
    int column = 1;
    if (arguments.contains("definition_path") && arguments.contains("definition_line")) {
        requested = std::filesystem::u8path(arguments["definition_path"].get<std::string>());
        line = arguments["definition_line"].get<int>();
        column = arguments.value("definition_column", 1);
    } else if (arguments.contains("path_hint") && arguments.contains("line")) {
        requested = std::filesystem::u8path(arguments["path_hint"].get<std::string>());
        line = arguments["line"].get<int>();
        column = arguments.value("column", 1);
    } else {
        error = "semantic diagnostics request requires a source location";
        return false;
    }

    std::filesystem::path candidate;
    if (!agent_lsp_repository_path(repository_root_, requested, candidate, error)) return false;
    std::error_code path_error;
    if (!std::filesystem::is_regular_file(candidate, path_error) || path_error) {
        error = "semantic source must be a file inside the configured repository"; return false;
    }
    if (line < 1 || column < 1) {
        error = "semantic diagnostics source position is invalid";
        return false;
    }
    std::error_code size_error;
    if (std::filesystem::file_size(candidate, size_error) > 4 * 1024 * 1024 || size_error) {
        error = "semantic diagnostics source is unavailable or exceeds the 4 MiB limit";
        return false;
    }
    constexpr size_t source_limit = 4 * 1024 * 1024;
    std::ifstream source(candidate, std::ios::binary);
    if (!source) { error = "source could not be opened"; return false; }
    std::string text(source_limit + 1, '\0');
    source.read(&text[0], static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(source.gcount()));
    if (source.bad() || text.size() > source_limit) { error = "source read failed or exceeded its byte limit"; return false; }
    std::istringstream lines(text);
    std::string source_line;
    bool line_found = false;
    for (int current = 1; current <= line && std::getline(lines, source_line); ++current) {
        if (current != line) continue;
        line_found = true;
        const auto symbol = arguments.value("symbol", std::string{});
        auto symbol_offset = source_line.find(symbol);
        if (symbol.empty() || symbol_offset == std::string::npos) {
            error = "Symbol does not occur on the requested source line; the location may be stale. Find the symbol again and use its current path and line.";
            return false;
        }
        const bool explicit_column = arguments.contains("definition_path") && arguments.contains("definition_line")
            ? arguments.contains("definition_column") : arguments.contains("column");
        if (explicit_column) {
            while (symbol_offset != std::string::npos && utf16_units(source_line, symbol_offset) != static_cast<size_t>(column - 1))
                symbol_offset = source_line.find(symbol, symbol_offset + symbol.size());
            if (symbol_offset == std::string::npos) { error = "Symbol does not match the explicit UTF-16 column; find its current location or omit the column when it is unambiguous."; return false; }
        } else if (source_line.find(symbol, symbol_offset + symbol.size()) != std::string::npos) {
            error = "symbol occurs more than once on the source line; provide an explicit column"; return false;
        }
        column = static_cast<int>(utf16_units(source_line, symbol_offset)) + 1;
    }
    if (!line_found) {
        error = "requested source line is unavailable";
        return false;
    }
    location = {candidate, agent_lsp_file_uri(candidate), std::move(text), line - 1, column - 1};
    return true;
}

bool agent_lsp_code_provider::open_location(const source_location & location, std::string & error) {
    return session_->open_document(location.uri, language_id(location.path), location.text, error);
}

common_tool_execution_result agent_lsp_code_provider::location_query(const json & arguments, const std::string & method) {
    source_location location;
    std::string error;
    // resolve_location and repository-path validation return fixed diagnostics;
    // they never include source contents or caller-supplied paths.
    if (!resolve_location(arguments, location, error)) return common_tool_execution_result::failure("tool.diagnostics.semantic.invalid_arguments", common_tool_failure_class::validation, false, error, error);
    if (language_id(location.path).empty()) return unsupported_language();
    if (!open_location(location, error)) return provider_error("tool.diagnostics.semantic.provider_unavailable", error);
    json response;
    auto params = json{{"textDocument", {{"uri", location.uri}}}, {"position", {{"line", location.line}, {"character", location.column}}}};
    if (method == "textDocument/references") params["context"] = {{"includeDeclaration", true}};
    if (!session_->request(method, params, response, error)) return provider_error("tool.diagnostics.semantic.provider_unavailable", error);
    json entries = json::array(), result;
    if (response.contains("error") && response["error"].value("code", 0) == -32601) return unsupported_feature(response);
    if (!result_array(response, result)) return provider_error("tool.diagnostics.semantic.invalid_result", "language server returned an invalid reference result");
    const auto limit = std::min<size_t>(arguments.value("max_results", 128), 128);
    bool incomplete = false;
    common_source_context_cache source_context;
    std::map<std::string, json> document_symbols;
    for (const auto & item : result) {
        if (entries.size() >= limit) break;
        json entry;
        if (!agent_lsp_project_location(item, repository_root_, entry, error)) { incomplete = true; continue; }
        if (language_id(std::filesystem::u8path(entry["path"].get<std::string>())).empty()) { incomplete = true; continue; }
        if (arguments.value("include_context", false)) {
            const auto path = entry["path"].get<std::string>();
            std::filesystem::path resolved;
            if (agent_lsp_repository_path(repository_root_, path, resolved, error))
                entry["context"] = source_context.get(resolved, entry["line"].get<size_t>());
            else entry["context"] = nullptr;
            entry["context_status"] = entry["context"].is_null() ? "unavailable" : "available";
            auto found = document_symbols.find(path);
            if (found == document_symbols.end() && document_symbols.size() < 16) {
                json symbols_response, symbols = nullptr;
                source_location reference_location;
                reference_location.uri = entry["uri"].get<std::string>();
                reference_location.line = entry["line"].get<int>() - 1;
                reference_location.column = entry["column"].get<int>() - 1;
                reference_location.path = resolved;
                if (common_source_read_text(resolved, reference_location.text) && open_location(reference_location, error) && session_->request("textDocument/documentSymbol",
                        {{"textDocument", {{"uri", reference_location.uri}}}}, symbols_response, error)) {
                    if (!result_array(symbols_response, symbols)) symbols = nullptr;
                }
                found = document_symbols.emplace(path, std::move(symbols)).first;
            }
            const bool available = found != document_symbols.end() && found->second.is_array();
            entry["enclosing_function"] = available ? agent_lsp_enclosing_function(found->second,
                entry["line"].get<int64_t>() - 1, entry["column"].get<int64_t>() - 1,
                entry["uri"].get<std::string>(), repository_root_, backend_) : json(nullptr);
            entry["enclosing_function_status"] = !available ? "unavailable" : entry["enclosing_function"].is_null() ? "not_reported" : "found";
        }
        entries.push_back(std::move(entry));
    }
    if (arguments.value("include_context", false)) common_source_limit_context(entries);
    auto output = coverage(result.size() > entries.size() && entries.size() >= limit, incomplete);
    output.update({{"backend", backend_}, {"semantic", true}, {"results", entries}, {"count", entries.size()}});
    return common_tool_execution_result::success(output.dump());
}

common_tool_execution_result agent_lsp_code_provider::references(const std::string & arguments_json) {
    std::unique_lock<std::mutex> lock(mutex_);
    std::string watch_error;
    if (!ensure_watcher(watch_error)) return provider_error("tool.diagnostics.references.provider_unavailable", watch_error);
    if (!wait_for_changes(lock)) return common_tool_execution_result::failure("tool.code.changes_pending", common_tool_failure_class::execution, true,
        "File changes are still being applied or require code.refresh; retry after reconciliation.");
    const auto arguments = json::parse(arguments_json, nullptr, false);
    if (!valid_arguments(arguments, 128)) return common_tool_execution_result::failure("tool.diagnostics.references.invalid_arguments", common_tool_failure_class::validation, false, "Reference arguments are invalid.");
    if (!synchronize_project_metadata(watch_error)) return provider_error("tool.diagnostics.references.provider_unavailable", watch_error);
    return location_query(arguments, "textDocument/references");
}

common_tool_execution_result agent_lsp_code_provider::call_hierarchy(const std::string & arguments_json) {
    std::unique_lock<std::mutex> lock(mutex_);
    std::string watch_error;
    if (!ensure_watcher(watch_error)) return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", watch_error);
    if (!wait_for_changes(lock)) return common_tool_execution_result::failure("tool.code.changes_pending", common_tool_failure_class::execution, true,
        "File changes are still being applied or require code.refresh; retry after reconciliation.");
    const auto arguments = json::parse(arguments_json, nullptr, false);
    if (!valid_arguments(arguments, 128)) return common_tool_execution_result::failure("tool.diagnostics.call_hierarchy.invalid_arguments", common_tool_failure_class::validation, false, "Call hierarchy arguments are invalid.");
    if (!synchronize_project_metadata(watch_error)) return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", watch_error);
    source_location location;
    std::string error;
    if (!resolve_location(arguments, location, error)) return common_tool_execution_result::failure("tool.diagnostics.call_hierarchy.invalid_arguments", common_tool_failure_class::validation, false, error, error);
    if (language_id(location.path).empty()) return unsupported_language();
    if (!open_location(location, error)) return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", error);
    json prepared;
    if (!session_->request("textDocument/prepareCallHierarchy", {{"textDocument", {{"uri", location.uri}}}, {"position", {{"line", location.line}, {"character", location.column}}}}, prepared, error)) return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", error);
    json items;
    if (prepared.contains("error") && prepared["error"].value("code", 0) == -32601) return unsupported_feature(prepared);
    if (!result_array(prepared, items)) return provider_error("tool.diagnostics.call_hierarchy.invalid_result", "language server returned an invalid call hierarchy selection");
    if (items.empty()) {
        // Reconcile the known document AST once before repeating selection.
        // The same authorized source location is retained across both requests.
        json parsed;
        if (!session_->request("textDocument/documentSymbol",
                {{"textDocument", {{"uri", location.uri}}}}, parsed, error))
            return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", error);
        if (!session_->request("textDocument/prepareCallHierarchy",
                {{"textDocument", {{"uri", location.uri}}},
                 {"position", {{"line", location.line}, {"character", location.column}}}}, prepared, error))
            return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", error);
        if (prepared.contains("error") && prepared["error"].value("code", 0) == -32601) return unsupported_feature(prepared);
    if (!result_array(prepared, items))
            return provider_error("tool.diagnostics.call_hierarchy.invalid_result", "language server returned an invalid call hierarchy selection");
    }
    if (items.size() > 1) return provider_error("tool.diagnostics.call_hierarchy.ambiguous", "source position resolved to multiple call hierarchy items");
    const auto direction = arguments.value("direction", std::string("both"));
    json callers = json::array(), callees = json::array();
    const auto limit = std::min<size_t>(arguments.value("max_results", 128), 128);
    bool truncated = false, incomplete = false;
    if (!items.empty()) {
        const auto & item = items[0];
        json selected;
        if (!agent_lsp_project_location(item, repository_root_, selected, error))
            return provider_error("tool.diagnostics.call_hierarchy.invalid_result", error);
        auto collect = [&](const char * method, json & output, bool incoming) {
            json response, result;
            if (!session_->request(method, {{"item", item}}, response, error)) return false;
            if (response.contains("error") && response["error"].value("code", 0) == -32601) { error = "LSP operation unsupported"; return false; }
            if (!result_array(response, result)) { error = "language server returned an invalid call hierarchy result"; return false; }
            for (const auto & entry : result) {
                if (callers.size() + callees.size() >= limit) { truncated = true; break; }
                json normalized;
                if (!agent_lsp_project_call(entry, item, incoming, repository_root_, normalized, error)) {
                    incomplete = true; continue;
                }
                if (language_id(std::filesystem::u8path(normalized["from"]["path"].get<std::string>())).empty() ||
                        language_id(std::filesystem::u8path(normalized["to"]["path"].get<std::string>())).empty()) {
                    incomplete = true; continue;
                }
                output.push_back(std::move(normalized));
            }
            return true;
        };
        if ((direction == "callers" || direction == "both") && !collect("callHierarchy/incomingCalls", callers, true))
            return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", error);
        if ((direction == "callees" || direction == "both") && !collect("callHierarchy/outgoingCalls", callees, false))
            return provider_error("tool.diagnostics.call_hierarchy.provider_unavailable", error);
    }
    auto output = coverage(truncated, incomplete);
    output.update({{"backend", backend_}, {"semantic", true}, {"callers", callers}, {"callees", callees},
        {"count", callers.size() + callees.size()}});
    return common_tool_execution_result::success(output.dump());
}

common_tool_execution_result agent_lsp_code_provider::syntax(const std::string & arguments_json) {
    const auto args = json::parse(arguments_json, nullptr, false);
    if (!args.is_object() || !args.contains("path") || !args["path"].is_string())
        return common_tool_execution_result::failure("tool.code.syntax.invalid_arguments", common_tool_failure_class::validation, false, "Syntax evidence requires a source path.");
    std::filesystem::path path;
    std::string error;
    if (!agent_lsp_repository_path(repository_root_, std::filesystem::u8path(args["path"].get<std::string>()), path, error))
        return common_tool_execution_result::failure("tool.code.syntax.invalid_path", common_tool_failure_class::validation, false, error);
    std::error_code source_error;
    if (!std::filesystem::is_regular_file(path, source_error) || source_error ||
            std::filesystem::file_size(path, source_error) > 4 * 1024 * 1024 || source_error)
        return provider_error("tool.code.syntax.unavailable", "Syntax source must be a regular file within the byte budget.");
    std::ifstream input(path, std::ios::binary);
    if (!input) return provider_error("tool.code.syntax.unavailable", "Source could not be opened.");
    std::string text(4 * 1024 * 1024 + 1, '\0');
    input.read(&text[0], static_cast<std::streamsize>(text.size())); text.resize(static_cast<size_t>(input.gcount()));
    if (input.bad() || text.size() > 4 * 1024 * 1024) return provider_error("tool.code.syntax.unavailable", "Source exceeds syntax budget.");
    auto observation = agent_code_syntax(args["path"], text, args.value("symbol", std::string{}), args.value("line", int64_t(0)), args.value("column", int64_t(0)));
    observation["source_hash"] = "sha256:" + hash_sha256_hex(text.data(), text.size());
    return common_tool_execution_result::success(observation.dump());
}
