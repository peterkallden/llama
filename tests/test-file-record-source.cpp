#include "agent/dataset/file-record-source.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using json = nlohmann::ordered_json;

static void check(bool value, const std::string & message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

int main() {
    const auto root =
        std::filesystem::temp_directory_path() /
        ("file-record-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    auto write = [&](const std::string & name, const std::string & text, bool append = false) {
        std::ofstream out(root / name, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
        out << text;
    };
    try {
        common_agent_file_record_source provider(root.string());
        std::string                     error;
        json                            source, result, next;
        write("a.log", "info start\nerror first\ninfo middle\nerror final\ninfo end\n");
        check(provider.open(
                  {
                      { "paths",          { "a.log" } },
                      { "parser_profile", "lines"     }
        },
                  source, error),
              error);
        json query = {
            { "dataset", "dataset://test"                                                                              },
            { "window",  "tail"                                                                                        },
            { "limit",   1                                                                                             },
            { "where",   json::array({ { { "field", "message" }, { "operator", "contains" }, { "value", "error" } } }) }
        };
        check(provider.query(source, query, {}, result, next, error), error);
        check(result["row_count"] == 1 && result.dump().find("error final") != std::string::npos &&
                  result.dump().find("error first") == std::string::npos,
              "filter-before-tail failed");
        const auto correlation = json{{"correlation_id", "error final"}};
        check(provider.query(source, correlation, {}, result, next, error), error);
        check(result["row_count"] == 1, "correlation literal did not select its record");
        check(!provider.query(source, json{{"correlation_field","trace_id"}}, {}, result, next, error),
              "field-only correlation accepted");
        query["context_before"] = 1;
        query["context_after"]  = 1;
        check(provider.query(source, query, {}, result, next, error), error);
        check(result.dump().find("info middle") != std::string::npos &&
                  result.dump().find("info end") != std::string::npos,
              "tail context lost");
        json continuous = {
            { "dataset",       "dataset://test" },
            { "limit",         1                },
            { "context_after", 1                }
        };
        check(provider.query(source, continuous, {}, result, next, error), error);
        check(result["row_count"] == 2 && result.dump().find("info middle") == std::string::npos,
              "head context expanded the match limit");
        json head = {
            { "dataset", "dataset://test" },
            { "limit",   2                }
        };
        check(provider.query(source, head, {}, result, next, error), error);
        auto saved = next;
        check(result["row_count"] == 2, "head count");
        check(provider.query(source, head, saved, result, next, error) &&
                  result.dump().find("info middle") != std::string::npos,
              error);
        auto changed     = head;
        changed["limit"] = 1;
        check(!provider.query(source, changed, saved, result, next, error), "cursor accepted changed query");
        for (const auto & profile : { "java", "dotnet", "rust" }) {
            std::string event = std::string(profile) == "java" ?
                                    "ERROR java.lang.RuntimeException: failed\n\tat Demo.main(Demo.java:2)\nCaused by: "
                                    "java.net.ConnectException: refused\n\tat Socket.connect(Socket.java:1)\n" :
                                std::string(profile) == "dotnet" ?
                                    "ERROR System.Exception: failed\n ---> System.IO.IOException: refused\n   at "
                                    "App.Main()\n   --- End of inner exception stack trace ---\n" :
                                    "thread 'main' panicked at src/main.rs:2:5:\n  connection refused\nstack "
                                    "backtrace:\n   0: panic_handler\n";
            write("event.log", event + "INFO next event\n");
            check(provider.open(
                      {
                          { "paths",          { "event.log" } },
                          { "parser_profile", profile         }
            },
                      source, error),
                  error);
            json filter = {
                { "dataset", "dataset://test"                                                                    },
                { "where",
                 json::array({ { { "field", "message" }, { "operator", "contains" }, { "value", "refused" } } }) }
            };
            check(provider.query(source, filter, {}, result, next, error), error);
            check(result["row_count"] == 1, "multiline split exception");
            const auto cols  = result["columns"];
            size_t     index = 0;
            while (cols[index] != "record_ref") {
                ++index;
            }
            json page;
            check(provider.record(source, result["rows"][0][index], 0, page, error), error);
            check(page["text"] == event, "whole stacktrace was not preserved");
            check(page["range"]["line_start"] == 1 && page["range"]["line_end"] == 4,
                  "multiline record range included its following event");
        }
        write("structured.jsonl", "{\"level\":\"info\",\"count\":1}\n{\"level\":\"error\",\"count\":2}\nbad json\n");
        check(provider.open(
                  {
                      { "paths",          { "structured.jsonl" } },
                      { "parser_profile", "jsonl"                }
        },
                  source, error),
              error);
        check(
            provider.query(
                source,
                {
                    { "where", json::array({ { { "field", "level" }, { "operator", "=" }, { "value", "error" } } }) }
        },
                {}, result, next, error),
            error);
        check(result["row_count"] == 1 && result["rejected"].size() == 1, "JSONL filtering/rejections");
        write("invalid.jsonl", std::string{});
        for (size_t i = 0; i < 30; ++i) {
            write("invalid.jsonl", "not json\n", true);
        }
        check(provider.open(
                  {
                      { "paths",          { "invalid.jsonl" } },
                      { "parser_profile", "jsonl"             }
        },
                  source, error),
              error);
        check(provider.query(source, {}, {}, result, next, error), error);
        check(
            result["rejected_count"] == 30 && result["rejected"].size() == 8 && result["rejections_truncated"] == true,
            "rejection diagnostics were not bounded");
        write("pages.log", "one\ntwo\nthree\n");
        check(provider.open(
                  {
                      { "paths",          { "pages.log" } },
                      { "parser_profile", "lines"         }
        },
                  source, error),
              error);
        check(provider.query(source,
                             {
                                 { "max_result_rows", 1 }
        },
                             {}, result, next, error),
              error);
        saved = next;
        check(result["row_count"] == 1 && result["result_truncated"] == true, "result row budget ignored");
        check(provider.query(source,
                             {
                                 { "max_result_rows", 1 }
        },
                             saved, result, next, error),
              error);
        check(result["row_count"] == 1 && result.dump().find("two") != std::string::npos,
              "buffered result page was lost");
        write("large.log", std::string(40000, 'x') + "\n");
        check(provider.open(
                  {
                      { "paths",          { "large.log" } },
                      { "parser_profile", "lines"         }
        },
                  source, error),
              error);
        check(provider.query(source,
                             {
                                 { "limit", 1 }
        },
                             {}, result, next, error),
              error);
        size_t ri = 0;
        while (result["columns"][ri] != "record_ref") {
            ++ri;
        }
        const auto reference = result["rows"][0][ri];
        json       fragment;
        size_t     offset = 0, total = 0;
        do {
            check(provider.record(source, reference, offset, fragment, error), error);
            total += fragment["text"].get<std::string>().size();
            offset = fragment["next_offset"];
        } while (!fragment["record_complete"].get<bool>());
        check(total == 40001, "record fragment byte loss");
        write("large.log", "replaced\n");
        check(!provider.record(source, reference, 0, fragment, error), "truncation accepted");
        check(!provider.open(
                  {
                      { "paths",          { "../outside.log" } },
                      { "parser_profile", "lines"              }
        },
                  source, error),
              "path traversal accepted");
        write("poll.log", "first\n");
        check(provider.open(
                  {
                      { "paths",          { "poll.log" } },
                      { "parser_profile", "lines"        }
        },
                  source, error),
              error);
        check(provider.query(source, {}, {}, result, next, error), error);
        saved = next;
        write("poll.log", "second\n", true);
        check(provider.query(source,
                             {
                                 { "poll", true }
        },
                             saved, result, next, error),
              error);
        check(result.dump().find("second") != std::string::npos && result.dump().find("first") == std::string::npos,
              "poll repeated/lost records");
        write("budget.log", std::string("line\n") + std::string(1000, 'x') + "\n");
        check(provider.open(
                  {
                      { "paths",          { "budget.log" } },
                      { "parser_profile", "lines"          }
        },
                  source, error),
              error);
        check(provider.query(source,
                             {
                                 { "max_scan_bytes", 10 }
        },
                             {}, result, next, error),
              error);
        check(result["scan_truncated"] == true && result["complete"] == false, "scan budget concealed");
        auto progress = next;
        bool finished = false;
        for (size_t attempt = 0; attempt < 120; ++attempt) {
            check(provider.query(source,
                                 {
                                     { "max_scan_bytes", 10 }
            },
                                 progress, result, next, error),
                  error);
            progress = next;
            if (result.dump().find(std::string(100, 'x')) != std::string::npos) {
                finished = true;
                break;
            }
        }
        check(finished, "cursor did not progress through a record larger than the scan budget");
        write("tail-budget.log", "error retained\ninfo middle\ninfo final\n");
        check(provider.open(
                  {
                      { "paths",          { "tail-budget.log" } },
                      { "parser_profile", "lines"               }
        },
                  source, error),
              error);
        json tail_budget = {
            { "window",         "tail"                                                                                        },
            { "limit",          1                                                                                             },
            { "max_scan_bytes", 18                                                                                            },
            { "where",          json::array({ { { "field", "message" }, { "operator", "contains" }, { "value", "error" } } }) }
        };
        check(provider.query(source, tail_budget, {}, result, next, error), error);
        progress = next;
        for (size_t attempt = 0; attempt < 10 && !result["exhausted"].get<bool>(); ++attempt) {
            check(provider.query(source, tail_budget, progress, result, next, error), error);
            progress = next;
        }
        check(result["exhausted"] == true && result.dump().find("error retained") != std::string::npos,
              "tail lost earlier matches across scan budgets");
        write("p1.log", "a\n");
        write("p2.log", "b\n");
        check(provider.open(
                  {
                      { "paths",          { "p1.log", "p2.log" } },
                      { "parser_profile", "lines"                }
        },
                  source, error),
              error);
        check(provider.query(source, {}, {}, result, next, error), error);
        saved = next;
        write("p1.log", "new one\n", true);
        write("p2.log", "new two\n", true);
        check(provider.query(source,
                             {
                                 { "poll", true }
        },
                             saved, result, next, error),
              error);
        check(result.dump().find("new one") != std::string::npos && result.dump().find("new two") != std::string::npos,
              "poll ignored append to an earlier file");
        std::filesystem::rename(root / "p1.log", root / "p1.old");
        write("p1.log", "replacement\n");
        check(!provider.query(source, {}, {}, result, next, error), "rotation was silently accepted");
        write("utf8.log", std::string(16383, 'x') + "å" + std::string(100, 'y') + "\n");
        check(provider.open(
                  {
                      { "paths",          { "utf8.log" } },
                      { "parser_profile", "lines"        }
        },
                  source, error),
              error);
        check(provider.query(source, {}, {}, result, next, error), error);
        ri = 0;
        while (result["columns"][ri] != "record_ref") {
            ++ri;
        }
        json utf;
        check(provider.record(source, result["rows"][0][ri], 0, utf, error), error);
        check(utf["next_offset"] == 16383, "UTF-8 fragment split a code point");
        write("growing.log", "old\n");
        check(provider.open(
                  {
                      { "paths",          { "growing.log" } },
                      { "parser_profile", "lines"           }
        },
                  source, error),
              error);
        write("growing.log", "new one\nnew two\n", true);
        check(provider.query(source, {}, {}, result, next, error), error);
        saved = next;
        std::filesystem::resize_file(root / "growing.log", 9);
        check(!provider.query(source,
                              {
                                  { "poll", true }
        },
                              saved, result, next, error),
              "cursor accepted truncation above the original open size");
        write("provisional.log", "ERROR broken\n  at Demo.main\n");
        check(provider.open(
                  {
                      { "paths",          { "provisional.log" } },
                      { "parser_profile", "java"                }
        },
                  source, error),
              error);
        check(provider.query(source, {}, {}, result, next, error), error);
        saved = next;
        check(result["provisional"] == true && result["complete"] == false,
              "open multiline event was treated as closed");
        write("provisional.log", "Caused by: refused\nINFO recovered\n", true);
        check(provider.query(source,
                             {
                                 { "poll", true }
        },
                             saved, result, next, error),
              error);
        check(result.dump().find("Caused by: refused") != std::string::npos,
              "poll did not reread the unclosed exception");
        std::error_code symlink_error;
        std::filesystem::create_symlink(root.parent_path(), root / "outside", symlink_error);
        if (!symlink_error) {
            check(!provider.open(
                      {
                          { "paths",          { "outside/not-allowed.log" } },
                          { "parser_profile", "lines"                       }
            },
                      source, error),
                  "symlink escape accepted");
        }
        std::filesystem::remove_all(root);
        std::cout << "file record contracts passed\n";
        return 0;
    } catch (const std::exception & exception) {
        std::cerr << exception.what() << '\n';
        std::filesystem::remove_all(root);
        return 1;
    }
}
