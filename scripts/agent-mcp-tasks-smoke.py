#!/usr/bin/env python3
"""Isolated MCP Tasks transport/restart smoke. Missing-model failures test mechanics, not model quality."""
import argparse
import json
import os
from pathlib import Path
import socket
from agent_smoke_support import readline_with_timeout
from contextlib import contextmanager, ExitStack
import subprocess
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import time
import urllib.error
import urllib.request


def unused_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--binary-dir", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--task", default="Return a short readiness message.")
    parser.add_argument("--inference-config", type=Path,
                        help="Copy only model definitions; credentials remain environment references")
    args = parser.parse_args()
    binaries = (args.binary_dir or args.build / "bin").resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    environment = os.environ.copy()
    environment["TASK_SMOKE_A"] = "fixture-a"
    environment["TASK_SMOKE_B"] = "fixture-b"
    checks = []
    with tempfile.TemporaryDirectory(prefix="mcp-tasks-smoke-") as temporary, ExitStack() as clients:
        root = Path(temporary)
        port = unused_port()
        tokens = [{"id": name, "token_env": "TASK_SMOKE_" + name.upper(), "audience": "llama-agent",
                   "namespace": "fixture", "project": name, "tool_profile": "minimal"} for name in ("a", "b")]
        config = {"schema_version": 1, "model": {"path": str(root / "missing.gguf")},
                  "tools": {"profile": "minimal"}, "runtime": {"n_predict": 32},
                  "stores": {"memory": {"backend": "in-memory"}, "plan": {"backend": "in-memory"},
                             "data": {"backend": "cozo", "path": str(root / "data.cozo")}},
                  "resources": {"blob_backend": "fs", "blob_root": str(root / "blobs"),
                                "metadata_backend": "cozo", "metadata_db": str(root / "resources.cozo")},
                  "mcp": {"inbound": {"enabled": True, "listen": "127.0.0.1", "port": port,
                                      "agent_tools": True, "tokens": tokens}}}
        if args.inference_config:
            source = json.loads(args.inference_config.read_text())
            config["model"] = source["model"]
            config["models"] = source["models"]
            config["bootstrap"] = {"package": str(Path(__file__).resolve().parents[1] / "docs/examples/agent-bootstrap-workflows-v1.json")}
            config["runtime"].update({"n_predict": 2048, "max_reflection_rounds": 1,
                "max_plan_revisions": 1, "max_research_iterations": 1})
        path = root / "daemon.json"
        path.write_text(json.dumps(config))
        endpoint = f"http://127.0.0.1:{port}/mcp"

        def request(method, params=None, modern=True, token="fixture-a", session=None, extension=True, extra=None):
            params = dict(params or {})
            headers = {"Content-Type": "application/json", "Authorization": "Bearer " + token,
                       "Accept": "application/json, text/event-stream"}
            if modern:
                params["_meta"] = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
                    "io.modelcontextprotocol/clientCapabilities": {"extensions": {"io.modelcontextprotocol/tasks": {}}} if extension else {}}
                headers.update({"MCP-Protocol-Version": "2026-07-28", "Mcp-Method": method})
                if method in ("tasks/get", "tasks/update", "tasks/cancel"):
                    headers["Mcp-Name"] = params.get("taskId", "")
                if method == "tools/call": headers["Mcp-Name"] = params["name"]
            elif session:
                headers.update({"MCP-Protocol-Version": "2025-11-25", "Mcp-Session-Id": session})
            headers.update(extra or {})
            message = {"jsonrpc": "2.0", "id": 1, "method": method, "params": params}
            req = urllib.request.Request(endpoint, json.dumps(message).encode(), headers)
            try:
                with urllib.request.urlopen(req, timeout=30) as response:
                    return response.status, json.load(response), dict(response.headers)
            except urllib.error.HTTPError as error:
                return error.code, json.load(error), dict(error.headers)

        def poll(task_id, modern=True, session=None):
            deadline = time.monotonic() + (240 if args.inference_config else 30)
            while time.monotonic() < deadline:
                _, reply, _ = request("tasks/get", {"taskId": task_id}, modern, session=session)
                assert "error" not in reply, reply
                value = reply["result"]
                if value["status"] != "working": return value
                time.sleep(0.02)
            raise AssertionError("task did not finish within fixture budget")

        @contextmanager
        def stdio_client(token="a", required=True, unavailable=False):
            provider_path = root / ("stdio-" + token + ".json")
            provider_path.write_text(json.dumps({"schema_version": 1, "tools": {"profile": "minimal", "providers": [{
                "id": "tasks", "transport": "http", "url": endpoint if not unavailable else "http://127.0.0.1:1/mcp",
                "required": required, "connect_timeout_ms": 200, "request_timeout_ms": 2000,
                "auth": {"type": "bearer", "token_env": "TASK_SMOKE_" + token.upper()},
                "allowed_tools": ["delegate_task", "summarize", "review_plan"]}]}}))
            with (args.output / ("stdio-" + token + ".log")).open("a") as diagnostic:
                child = subprocess.Popen([str(binaries / "llama-agent-mcp-stdio-server"), "--config", str(provider_path),
                    "--task-provider", "tasks", "--backend", "in-memory", "--plan-backend", "in-memory"],
                    stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=diagnostic, text=True, env=environment)
                def call(method, params=None, modern=True, extension=True):
                    params = dict(params or {})
                    if modern:
                        params["_meta"] = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
                            "io.modelcontextprotocol/clientCapabilities": {"extensions": {"io.modelcontextprotocol/tasks": {}}} if extension else {}}
                    child.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 71, "method": method, "params": params}) + "\n")
                    child.stdin.flush()
                    line = readline_with_timeout(child.stdout)
                    assert line, "stdio exited; inspect diagnostic log"
                    response = json.loads(line)
                    assert response["id"] == 71
                    return response
                try:
                    yield call, child
                finally:
                    if child.poll() is None: child.terminate()
                    child.wait(timeout=10)

        task_id = None
        for iteration in range(2):
            with (args.output / f"daemon-{iteration}.log").open("w") as log:
                process = subprocess.Popen([str(binaries / "llama-agent-daemon"), "--config", str(path)],
                    stdin=subprocess.PIPE, stdout=log, stderr=log, env=environment)
                try:
                    for _ in range(150):
                        assert process.poll() is None, "daemon startup failed; inspect log"
                        try:
                            status, discovery, _ = request("server/discover")
                            break
                        except (OSError, ValueError): time.sleep(0.1)
                    else: raise AssertionError("daemon readiness timed out")
                    assert status == 200 and "io.modelcontextprotocol/tasks" in discovery["result"]["capabilities"]["extensions"]
                    if iteration == 0:
                        _, started, _ = request("tools/call", {"name": "delegate_task", "arguments": {
                            "task": args.task, "thinking_mode": "research", "max_reflection_rounds": 1, "max_plan_revisions": 1, "max_research_iterations": 1, "max_tool_rounds": 4}})
                        assert "result" in started and started["result"]["resultType"] == "task", started
                        task_id = started["result"]["taskId"]
                        terminal = poll(task_id)
                        assert terminal["status"] in ("completed", "failed"), terminal
                        if not args.inference_config and terminal["status"] == "completed": assert terminal["result"]["isError"], terminal
                        (args.output / ("inference-result.json" if args.inference_config else "expected-missing-model-result.json")).write_text(json.dumps(terminal, indent=2))
                        _, denied, _ = request("tasks/get", {"taskId": task_id}, token="fixture-b")
                        _, missing, _ = request("tasks/get", {"taskId": "task-nonexistent"})
                        assert denied["error"]["code"] == missing["error"]["code"] == -32602
                        _, denied, _ = request("tasks/cancel", {"taskId": task_id}, token="fixture-b")
                        assert denied["error"]["code"] == -32602
                        _, cap, _ = request("tasks/get", {"taskId": task_id}, extension=False)
                        assert cap["error"]["code"] == -32021
                        status, mismatch, _ = request("tasks/get", {"taskId": task_id}, extra={"Mcp-Name": "wrong"})
                        assert status == 400 and mismatch["error"]["code"] == -32020
                        _, updated, _ = request("tasks/update", {"taskId": task_id, "inputResponses": {"unknown": {"action": "accept"}}})
                        assert updated["result"] == {"resultType": "complete"}
                        _, cancelled, _ = request("tasks/cancel", {"taskId": task_id})
                        assert cancelled["result"] == {"resultType": "complete"}
                        assert poll(task_id)["status"] == terminal["status"]
                        _, old_method, _ = request("tasks/result", {"taskId": task_id})
                        assert old_method["error"]["code"] == -32601
                        _, init, headers = request("initialize", {"protocolVersion": "2025-11-25"}, False)
                        session = headers["Mcp-Session-Id"]
                        _, created, _ = request("tools/call", {"name": "math.calculate", "arguments": {"expression": "2+2"},
                            "task": {"ttl": 60000}}, False, session=session)
                        legacy_id = created["result"]["task"]["taskId"]
                        legacy = poll(legacy_id, False, session)
                        assert legacy["status"] == "completed", legacy
                        _, value, _ = request("tasks/result", {"taskId": legacy_id}, False, session=session)
                        assert not value["result"]["isError"], value
                        _, init, headers_b = request("initialize", {"protocolVersion": "2025-11-25"}, False, token="fixture-b")
                        _, private, _ = request("tasks/list", modern=False, token="fixture-b", session=headers_b["Mcp-Session-Id"])
                        assert not private["result"]["tasks"], private
                        with stdio_client() as (call, _):
                            assert "io.modelcontextprotocol/tasks" in call("server/discover")["result"]["capabilities"]["extensions"]
                            assert call("tasks/get", {"taskId": task_id})["result"] == terminal
                            assert call("tasks/get", {"taskId": task_id}, extension=False)["error"]["code"] == -32021
                            new = call("tools/call", {"name": "summarize", "arguments": {"text": "A short fixture."}})["result"]
                            assert new["resultType"] == "task", new
                            stdio_task_id = new["taskId"]
                            stdio_terminal = poll(stdio_task_id)
                            initialized = call("initialize", {"protocolVersion": "2025-11-25"}, False)
                            assert "tasks" in initialized["result"]["capabilities"]
                            assert call("tasks/get", {"taskId": task_id}, False)["result"]["taskId"] == task_id
                        persistent_call, _ = clients.enter_context(stdio_client())
                        persistent_call("initialize", {"protocolVersion": "2025-11-25"}, False)
                        assert persistent_call("tasks/get", {"taskId": task_id}, False)["result"]["taskId"] == task_id
                        with stdio_client("b") as (call, _):
                            assert call("tasks/get", {"taskId": task_id})["error"]["code"] == -32602
                            assert call("tasks/cancel", {"taskId": task_id})["error"]["code"] == -32602
                        with stdio_client(required=False, unavailable=True) as (call, _):
                            assert "io.modelcontextprotocol/tasks" not in call("server/discover")["result"]["capabilities"].get("extensions", {})
                        with stdio_client(required=True, unavailable=True) as (_, child):
                            assert child.wait(timeout=10) != 0
                        checks.extend(["stdio forwarding, cross-client ownership and optional/required readiness",
                            "stdio agent task stays in daemon after client disconnect"])
                        checks.extend(["modern task admission and terminal outcome through real dispatcher",
                            "project isolation, capability negotiation and task routing headers", "legacy task creation/result and private listing",
                            "update acknowledgement and cancellation/completion race semantics"])
                    else:
                        restored = poll(task_id)
                        assert restored == terminal, (restored, terminal)
                        with stdio_client() as (call, _):
                            assert call("tasks/get", {"taskId": stdio_task_id})["result"] == stdio_terminal
                        assert persistent_call("tasks/get", {"taskId": task_id}, False)["result"]["taskId"] == task_id
                        checks.append("terminal task result survived daemon, client and Cozo restart; legacy session recovered")
                finally:
                    process.terminate(); process.wait(timeout=20)
        clients.close()
        if not args.inference_config:
            seen, release = threading.Event(), threading.Event()
            class InferenceFixture(BaseHTTPRequestHandler):
                def log_message(self, *_): pass
                def do_POST(self):
                    self.rfile.read(int(self.headers.get("Content-Length", 0)))
                    seen.set()
                    release.wait(20)
                    body = json.dumps({"choices": [{"finish_reason": "stop", "message": {
                        "role": "assistant", "content": "fixture response"}}]}).encode()
                    try:
                        self.send_response(200)
                        self.send_header("Content-Type", "application/json")
                        self.send_header("Content-Length", str(len(body)))
                        self.end_headers(); self.wfile.write(body)
                    except (BrokenPipeError, ConnectionResetError): pass
            fixture = ThreadingHTTPServer(("127.0.0.1", 0), InferenceFixture)
            fixture.daemon_threads = True
            fixture_thread = threading.Thread(target=fixture.serve_forever, daemon=True)
            fixture_thread.start()
            config["model"] = {"backend": "http", "profile": "fixture"}
            config["models"] = {"schema_version": 1, "bases": {"fixture": {"kind": "generation", "backend": "http",
                "endpoint": "http://127.0.0.1:" + str(fixture.server_port), "model_id": "fixture", "load": "lazy",
                "supports_json_schema": True, "supports_native_tool_calls": True, "request_timeout_ms": 10000}},
                "profiles": {"fixture": {"base": "fixture", "context_size": 8192, "tool_output_format": "native"}},
                "routing": {"default_profile": "fixture"}}
            path.write_text(json.dumps(config))
            interrupted_id = None
            try:
                for iteration in range(2):
                    with (args.output / f"active-{iteration}.log").open("w") as log:
                        process = subprocess.Popen([str(binaries / "llama-agent-daemon"), "--config", str(path)],
                            stdin=subprocess.PIPE, stdout=log, stderr=log, env=environment)
                        try:
                            for _ in range(150):
                                assert process.poll() is None, "active fixture startup failed"
                                try: request("server/discover"); break
                                except OSError: time.sleep(0.1)
                            else: raise AssertionError("active fixture readiness timed out")
                            if iteration == 0:
                                _, reply, _ = request("tools/call", {"name": "delegate_task", "arguments": {"task": "fixture cancellation"}})
                                active_id = reply["result"]["taskId"]
                                assert seen.wait(10), "inference fixture was not reached"
                                assert request("tasks/get", {"taskId": active_id})[1]["result"]["status"] == "working"
                                request("tasks/cancel", {"taskId": active_id})
                                release.set()
                                assert poll(active_id)["status"] == "cancelled"
                                seen.clear(); release.clear()
                                _, reply, _ = request("tools/call", {"name": "delegate_task", "arguments": {"task": "fixture interruption"}})
                                interrupted_id = reply["result"]["taskId"]
                                assert seen.wait(10)
                                process.kill(); process.wait(timeout=10)
                                release.set()
                            else:
                                interrupted = poll(interrupted_id)
                                assert interrupted["status"] == "failed" and "restart" in interrupted["error"]["message"], interrupted
                                checks.append("active cancellation and interrupted-task recovery without replay")
                        finally:
                            if process.poll() is None: process.terminate()
                            process.wait(timeout=20)
            finally:
                release.set(); fixture.shutdown(); fixture.server_close(); fixture_thread.join(timeout=5)
    inference_ok = bool(args.inference_config and terminal["status"] == "completed" and not terminal["result"].get("isError", False))
    (args.output / "summary.json").write_text(json.dumps({"checks": checks, "model_inference": bool(args.inference_config),
        "inference_success": inference_ok, "quality_evaluation": False}, indent=2) + "\n")
    if args.inference_config:
        print("real inference success=" + str(inference_ok))
    print("\n".join(checks))


if __name__ == "__main__":
    main()
