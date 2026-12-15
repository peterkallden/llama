#!/usr/bin/env python3
"""Exercise scoped context composition over MCP with isolated Cozo stores, no model."""
import argparse
import json
import os
from pathlib import Path
import queue
import subprocess
import tempfile
import threading


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--binary-dir", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--fixture-builder", type=Path)
    args = parser.parse_args()
    binaries = (args.binary_dir or args.build / "bin").resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    repository = Path(__file__).resolve().parents[1]
    configured = json.loads((repository / "docs/examples/agent-host-config-codex-mcp-tools.json").read_text())
    assert "context.resolve" in configured["tools"]["capabilities"]["codex.audit.tools"]
    checks = []
    with tempfile.TemporaryDirectory(prefix="context-resolve-smoke-") as temporary:
        root = Path(temporary)
        source = root / "source"
        source.mkdir()
        (source / "README.md").write_text("Context fixture evidence.\n")
        config = {"schema_version": 1,
                  "stores": {"data": {"backend": "cozo", "path": str(root / "data.cozo")}},
                  "diagnostics": {"semantic_backend": "text"},
                  "tools": {"profile": "context-smoke",
                            "capabilities": {"context-smoke": ["context.resolve", "repository.read", "memory.search"]},
                            "profiles": {"context-smoke": {"include_capabilities": ["context-smoke"]}}}}
        config_path = root / "config.json"
        config_path.write_text(json.dumps(config))
        subprocess.run([str((args.fixture_builder or binaries / "test-memory-retrieval").resolve()), "--seed-mcp-fixture", str(root / "memory.cozo")], check=True)
        command = [str(binaries / "llama-agent-mcp-stdio-server"),
                   "--config", str(config_path), "--tool-profile", "context-smoke",
                   "--repository-root", str(source), "--memory-scope", "project",
                   "--memory-namespace", "context-smoke", "--memory-project", "isolated",
                   "--backend", "cozo", "--memory-db", str(root / "memory.cozo"),
                   "--plan-backend", "cozo", "--plan-db", str(root / "plans.cozo"),
                   "--resource-blob-backend", "fs", "--resource-blob-root", str(root / "blobs"),
                   "--resource-metadata-backend", "cozo", "--resource-metadata-db", str(root / "resources.cozo")]
        env = dict(os.environ, LLAMA_CACHE=str(root / "cache"))
        with (args.output / "stderr.log").open("w") as diagnostics, (args.output / "protocol.jsonl").open("w") as trace:
            process = subprocess.Popen(command, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                       stderr=diagnostics, text=True, encoding="utf-8")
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
                line = lines.get(timeout=30)
                assert line is not None, "server closed stdout"
                reply = json.loads(line)
                trace.write(json.dumps({"request": message, "response": reply}) + "\n")
                trace.flush()
                assert reply.get("id") == request_id and "error" not in reply, reply
                return reply["result"]

            def resolve(sources, budget=6000):
                return rpc("tools/call", {"name": "context.resolve", "arguments": {
                    "query": "fixture", "budget_chars": budget, "sources": sources}})

            try:
                rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": {}})
                names = {tool["name"] for tool in rpc("tools/list", {})["tools"]}
                assert "context.resolve" in names and "plan.get" not in names, names
                result = resolve([{"tool": "repository.read", "arguments": {"path": "README.md", "start_line": 1, "end_line": 1}},
                                  {"tool": "memory.search", "arguments": {"query": "fixture", "limit": 2}}])
                assert not result.get("isError"), result
                context = result["structuredContent"]["result"]
                assert context["persisted"] is False and context["complete"] is False
                assert [section["status"] for section in context["sections"]] == ["observed", "observed"], context
                assert len(json.dumps(context, separators=(",", ":"), ensure_ascii=False)) <= 6000
                checks.append("exposed_and_composed_repository_and_memory")
                memory = rpc("tools/call", {"name": "memory.search", "arguments": {"query": "fixture", "limit": 8}})
                assert not memory.get("isError"), memory
                matches = {item["memory"]["id"]: item for item in memory["structuredContent"]["result"]["results"]}
                assert set(matches) == {"fixture-seed", "fixture-related"}, matches
                assert matches["fixture-seed"]["match"]["basis"] == "text", matches
                assert matches["fixture-related"]["match"]["basis"] == "relations", matches
                assert matches["fixture-related"]["match"]["establishes_truth"] is False, matches
                empty = rpc("tools/call", {"name": "memory.search", "arguments": {"query": "absentneedle"}})
                assert not empty.get("isError") and not empty["structuredContent"]["result"]["results"], empty
                checks.append("cozo_relevance_and_relation_explanations_without_unrelated_rule")
                result = rpc("tools/call", {"name": "context.resolve", "arguments": {"query": "fixture", "budget_chars": 6000, "graph_limit": 6}})
                assert not result.get("isError"), result
                assert len(json.dumps(result["structuredContent"]["result"], separators=(",", ":"), ensure_ascii=False)) <= 6000
                checks.append("explicit_graph_limit_exposed_and_bounded")
                for tool, arguments in [("plan.get", {}), ("memory.get", {"id": "not-exposed"})]:
                    result = resolve([{"tool": tool, "arguments": arguments}])
                    assert not result.get("isError"), result
                    section = result["structuredContent"]["result"]["sections"][0]
                    assert section["status"] == "unavailable" and section["reason"] == "source_not_authorized_in_view", section
                checks.append("unbound_plan_and_hidden_source_reported_without_execution")
                result = resolve([{"tool": "repository.read", "arguments": {"path": "../outside.txt"}}])
                assert not result.get("isError"), result
                assert result["structuredContent"]["result"]["sections"][0]["status"] == "failed", result
                checks.append("delegated_repository_boundary_preserved")
                result = resolve([{"tool": "repository.read", "arguments": {"path": "README.md"}}], 512)
                if result.get("isError"):
                    assert result.get("errorInfo", {}).get("class") == "limit", result
                else:
                    context = result["structuredContent"]["result"]
                    assert len(json.dumps(context, separators=(",", ":"), ensure_ascii=False)) <= 512, context
                checks.append("small_budget_bounded_or_explicit_limit")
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
    (args.output / "result.json").write_text(json.dumps({"checks": checks, "model_used": False}, indent=2) + "\n")
    print("Context resolve smoke passed: " + ", ".join(checks))


if __name__ == "__main__":
    main()
