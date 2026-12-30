#!/usr/bin/env python3
"""Exercise real file-record tools over MCP stdio; no model or simulated tools."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from agent_smoke_support import readline_with_timeout


def require(value, message):
    if not value:
        raise RuntimeError(message)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--backend", choices=("cozo", "sqlite"), default="cozo")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    fixture = Path(__file__).resolve().parents[1] / "tests/fixtures/log-records/java.log"
    with tempfile.TemporaryDirectory(prefix="file-record-mcp-") as temporary:
        root = Path(temporary)
        files = root / "files"
        files.mkdir()
        shutil.copyfile(fixture, files / "java.log")
        events = files / "events.jsonl"
        events.write_text('{"level":"info","id":1}\n{"level":"error","id":2}\n')
        config = {"schema_version": 1,
                  "tools": {"profile": "developer-read", "repository_root": str(files),
                            "repository_namespace": "test", "repository_project": "file-record-smoke"},
                  "stores": {"data": {"backend": args.backend, "path": str(root / "data.db")}}}
        config_path = root / "config.json"
        config_path.write_text(json.dumps(config))
        command = [str(args.binary.resolve()), "--config", str(config_path),
                   "--backend", "in-memory", "--plan-backend", "in-memory",
                   "--resource-blob-backend", "in-memory", "--resource-metadata-backend", "in-memory",
                   "--memory-namespace", "test", "--memory-project", "file-record-smoke"]
        with (args.output / "server.stderr.log").open("w") as errors, \
                (args.output / "protocol.jsonl").open("w") as trace:
            process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                       stderr=errors, text=True, encoding="utf-8")
            sequence = 0

            def rpc(method, params):
                nonlocal sequence
                sequence += 1
                request = {"jsonrpc": "2.0", "id": sequence, "method": method, "params": params}
                trace.write(json.dumps({"request": request}) + "\n")
                trace.flush()
                process.stdin.write(json.dumps(request) + "\n")
                process.stdin.flush()
                response = json.loads(readline_with_timeout(process.stdout, timeout=60))
                trace.write(json.dumps({"response": response}) + "\n")
                trace.flush()
                require(response.get("id") == sequence and "error" not in response, str(response))
                return response["result"]

            def call(name, arguments):
                result = rpc("tools/call", {"name": name, "arguments": arguments})
                require(not result.get("isError"), str(result))
                payload = result.get("structuredContent")
                if payload is None:
                    payload = json.loads(next(item["text"] for item in result["content"] if item["type"] == "text"))
                require(payload.get("ok", True), str(payload))
                return payload.get("result", payload)

            def cell(result, column):
                return result["rows"][0][result["columns"].index(column)]

            try:
                rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": {},
                                   "clientInfo": {"name": "file-record-smoke", "version": "1"}})
                process.stdin.write('{"jsonrpc":"2.0","method":"notifications/initialized"}\n')
                process.stdin.flush()
                tools = {item["name"]: item for item in rpc("tools/list", {})["tools"]}
                require({"dataset.open", "dataset.record", "data.query"} <= tools.keys(), "missing file tools")
                require("window" in tools["data.query"]["inputSchema"]["properties"], "MCP lost stream schema")
                opened = call("dataset.open", {"paths": ["java.log"], "parser_profile": "java"})
                query = call("data.query", {"dataset": opened["dataset"], "where": [
                    {"field": "message", "operator": "contains", "value": "Connection refused"}]})
                require(query["row_count"] == 1 and not cell(query, "text_complete"), "expected an excerpt")
                record = call("dataset.record", {"dataset": opened["dataset"], "record_ref": cell(query, "record_ref")})
                require(record["record_complete"] and "Caused by:" in record["text"], "stacktrace lost its cause")
                require(record["range"]["line_start"] == 2 and record["range"]["line_end"] == 11, "wrong source range")
                structured = call("dataset.open", {"paths": ["events.jsonl"], "parser_profile": "jsonl"})
                tail = call("data.query", {"dataset": structured["dataset"], "window": "tail", "limit": 1,
                                           "where": [{"field": "level", "operator": "=", "value": "error"}]})
                require(cell(tail, "id") == 2 and tail["complete"], "filtered tail failed")
                with events.open("a") as append:
                    append.write('{"level":"error","id":3}\n')
                polled = call("data.query", {"dataset": structured["dataset"], "cursor": tail["poll_cursor"], "poll": True})
                require(polled["row_count"] == 1 and cell(polled, "id") == 3, "poll repeated or lost a record")
                proof = {"backend": args.backend, "passed": True, "java_lines": [2, 11],
                         "stacktrace_complete": record["record_complete"], "polled_id": cell(polled, "id")}
                (args.output / "result.json").write_text(json.dumps(proof, indent=2) + "\n")
                print(json.dumps(proof))
            finally:
                process.stdin.close()
                try:
                    process.wait(timeout=15)
                except subprocess.TimeoutExpired:
                    process.terminate()
                    process.wait(timeout=15)
                require(process.returncode == 0, "MCP server exited " + str(process.returncode))


if __name__ == "__main__":
    main()
