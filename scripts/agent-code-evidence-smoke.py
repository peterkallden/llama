#!/usr/bin/env python3
"""Exercise clangd-scoped contract evidence and compact impact via isolated MCP."""
import argparse
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import tempfile
import threading


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--binary-dir", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    binaries = (args.binary_dir or args.build / "bin").resolve()
    clangd = shutil.which("clangd")
    if not clangd:
        print("clangd unavailable; code evidence smoke skipped")
        return 77
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="code-evidence-smoke-") as temporary:
        root = Path(temporary)
        source = root / "source"
        source.mkdir()
        (source / "tests").mkdir()
        (source / "fixture.h").write_text("// Header contract: input must be positive.\nint lookup(int value);\n// Other overload.\nint lookup(double value);\n")
        (source / "fixture.cpp").write_text(
            "#include <cassert>\n#include \"fixture.h\"\n// Input must be positive.\nint lookup(int value) {\n" +
            "  // Deliberately exceed the old snippet length.\n" * 20 +
            "  assert(value > 0);\n  if (value < 0 ||\n      value > 100) {\n    return 0;\n  }\n  if (value == 0)\n    throw \"bad input\";\n  return value;\n}\n"
            "int unrelated() { assert(false); return 0; }\n")
        (source / "tests/test.cpp").write_text("int lookup(int);\nint check() { return lookup(1); }\n")
        database = [{"directory": str(source), "file": str(source / file),
                     "arguments": ["clang++", "-std=c++17", "-c", str(source / file)]}
                    for file in ("fixture.cpp", "tests/test.cpp")]
        (source / "compile_commands.json").write_text(json.dumps(database))
        config = {"schema_version": 1,
                  "stores": {"data": {"backend": "cozo", "path": str(root / "data.cozo")}},
                  "diagnostics": {"semantic_backend": "clangd", "clangd_executable": clangd,
                                  "compile_commands": str(source)},
                  "tools": {"profile": "evidence-smoke", "capabilities": {"evidence-smoke": [
                      "code.contracts", "code.change_impact", "resource.read"]},
                      "profiles": {"evidence-smoke": {"include_capabilities": ["evidence-smoke"]}}}}
        config_path = root / "config.json"
        config_path.write_text(json.dumps(config))
        command = [str(binaries / "llama-agent-mcp-stdio-server"),
                   "--config", str(config_path), "--tool-profile", "evidence-smoke",
                   "--repository-root", str(source), "--memory-scope", "project",
                   "--memory-namespace", "evidence-smoke", "--memory-project", "isolated",
                   "--backend", "cozo", "--memory-db", str(root / "memory.cozo"),
                   "--plan-backend", "cozo", "--plan-db", str(root / "plans.cozo"),
                   "--resource-blob-backend", "fs", "--resource-blob-root", str(root / "blobs"),
                   "--resource-metadata-backend", "cozo", "--resource-metadata-db", str(root / "resources.cozo")]
        with (args.output / "stderr.log").open("w") as diagnostics, (args.output / "protocol.jsonl").open("w") as trace:
            process = subprocess.Popen(command, env=dict(os.environ, LLAMA_CACHE=str(root / "cache")),
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=diagnostics,
                                       text=True, encoding="utf-8")
            lines = queue.Queue()

            def receive():
                for line in process.stdout:
                    lines.put(line)
                lines.put(None)

            reader = threading.Thread(target=receive, daemon=True)
            reader.start()
            request_id = 0

            def rpc(method, params):
                nonlocal request_id
                request_id += 1
                message = {"jsonrpc": "2.0", "id": request_id, "method": method, "params": params}
                process.stdin.write(json.dumps(message) + "\n")
                process.stdin.flush()
                line = lines.get(timeout=60)
                assert line is not None, "server closed stdout"
                reply = json.loads(line)
                trace.write(json.dumps({"request": message, "response": reply}) + "\n")
                trace.flush()
                assert reply.get("id") == request_id and "error" not in reply, reply
                return reply["result"]

            def call(name, arguments):
                response = rpc("tools/call", {"name": name, "arguments": arguments})
                assert not response.get("isError"), response
                return response["structuredContent"]["result"]

            try:
                rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}})
                definitions = {tool["name"]: tool for tool in rpc("tools/list", {})["tools"]}
                assert "include_tests" in definitions["code.contracts"]["inputSchema"]["properties"]
                target = {"path": "fixture.cpp", "symbol": "lookup", "line": 4, "column": 5}
                contracts = call("code.contracts", target)
                assert contracts["function_scope"]["status"] == "provider_extent", contracts
                assert contracts["function_scope"]["complete"] is True, contracts
                assert len(contracts["assertion_candidates"]) == 1, contracts
                assert contracts["assertion_candidates"][0]["source_line"]["line"] == 25, contracts
                assert len(contracts["validation_candidates"]) == 2, contracts
                assert len(contracts["documentation_candidates"]) == 2, contracts
                assert contracts["test_candidates"]["status"] == "not_requested", contracts
                assert any(item["path"] == "fixture.h" and item["basis"] == "clangd_declaration" for item in contracts["documentation_candidates"]), contracts
                assert all("Other overload" not in item["source_line"]["text"] for item in contracts["documentation_candidates"]), contracts
                assert contracts["validation_candidates"][0]["source_range"]["end_line"] > contracts["validation_candidates"][0]["source_range"]["start_line"], contracts
                contracts = call("code.contracts", dict(target, include_documentation=False, include_tests=True))
                assert contracts["documentation_status"] == "not_requested", contracts
                assert all(not item["arguments"].get("include_declarations") for item in contracts["evidence"] if item["tool"] == "code.symbols"), contracts
                assert any(item["tool"] == "repository.search" for item in contracts["sections"]), contracts
                compact = call("code.change_impact", dict(target, output_format="compact_dsl", include_tests=False))
                assert "target_excerpt:" not in compact["dsl"], compact
                assert "not_requested" in compact["dsl"], compact
                content, offset = "", 0
                while True:
                    resource = call("resource.read", {"uri": compact["resource_ref"], "offset": offset, "max_bytes": 262144})
                    content += resource["content"]
                    if not resource["range"]["has_more"]:
                        break
                    next_offset = resource["range"]["next_offset"]
                    assert next_offset > offset, resource["range"]
                    offset = next_offset
                raw = json.loads(content)
                assert any(item["tool"] == "repository.read" and item["observation"].get("lines") for item in raw["evidence"]), raw
                assert all(item["tool"] != "repository.search" for item in raw["evidence"]), raw
                verbose = call("code.change_impact", dict(target, output_format="compact_dsl", include_excerpts=True, include_tests=False))
                assert "target_excerpt:" in verbose["dsl"], verbose
                legacy = call("code.change_impact", dict(target, include_tests=False))
                assert any(item["tool"] == "repository.read" and item["observation"].get("lines") for item in legacy["evidence"]), legacy
            finally:
                process.stdin.close()
                try:
                    code = process.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
                    raise
                reader.join(timeout=5)
                assert code == 0, code
    (args.output / "result.json").write_text(json.dumps({"model_used": False, "clangd": clangd,
        "checks": ["real_function_extent", "deep_assertion", "unrelated_function_excluded",
                   "separate_documentation_validation", "optional_tests", "compact_excerpt_opt_in",
                   "retained_raw_evidence", "legacy_json_excerpts", "header_declaration_documentation", "multiline_guard_ranges", "overload_documentation_isolation"]}, indent=2) + "\n")
    print("Code evidence MCP smoke passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
