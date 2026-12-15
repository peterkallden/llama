#!/usr/bin/env python3
"""Exercise real web/daemon/Cozo/patch boundaries with scripted HTTP inference.

Only generation is a fixture. Permissions, questions, review, continuation,
source selection, file publication and readback use production implementations.
"""
import argparse
import http.server
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import threading
import time
import urllib.error
import urllib.request
import uuid


def port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--daemon", required=True)
    parser.add_argument("--web", required=True)
    parser.add_argument("--group", action="store_true")
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix="llama-review-chain-"))
    processes, logs, generations, errors = [], [], [], []
    tools = ["interaction.request", "repository.read", "workspace.read", "workspace.patch", "plan.get"]
    plan = {"goal": "Ask, inspect, request review, then verify the approved setting", "steps": [
        {"tool": "interaction.request", "as": "choice", "args": {
            "title": "Language", "message": "Choose Python or Rust", "schema": {
                "type": "object", "properties": {"setting": {"type": "string", "enum": ["language=Python", "language=Rust"]}},
                "required": ["setting"]}}},
        {"tool": "repository.read", "as": "read", "args": {"path": "settings.txt"}},
        {"tool": "workspace.patch", "args": {"path": "settings.txt", "based_on": "$read.read_ref", "operations": [
            {"type": "replace_range", "start_line": 1, "end_line": 1, "content": "$choice.answer.content.setting"}]}},
        {"tool": "workspace.read", "args": {"path": "settings.txt"}},
    ]}

    if args.group:
        patch = plan["steps"][2]["args"]
        plan["steps"][2]["args"] = {"changes": [dict(patch), {**patch, "path": "second.txt", "based_on": "$second_read.read_ref"}]}
        plan["steps"].insert(2, {"tool": "workspace.read", "as": "second_read", "args": {"path": "second.txt"}})

    class Model(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_POST(self):
            try:
                body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                generations.append(body)
                schema = body.get("response_format", {}).get("json_schema", {}).get("schema", {})
                wrapped = "value" in schema.get("properties", {})
                value_schema = schema["properties"]["value"] if wrapped else schema
                branches = value_schema.get("oneOf", [value_schema])
                props = branches[0].get("properties", {})
                prompt = "\n".join(message.get("content", "") for message in body["messages"])
                if "goal" in props and "steps" in props:
                    value = plan
                elif "route_id" in props:
                    value = {"route_id": "normal-plan", "confidence": 1.0}
                elif "assurance_action" in props:
                    value = {"assurance_action": "accept", "task_outcome": "satisfied"}
                elif "decision" in props:
                    value = {"decision": "accept", "ready_to_answer": True}
                    if "task_outcome" in props:
                        value["task_outcome"] = "satisfied"
                elif "summary" in props:
                    value = {"summary": "The native operation completed", "observations": []}
                elif "families" in props:
                    value = {"families": ["interaction", "repository", "workspace"]}
                    if "needs_tools" in props:
                        value["needs_tools"] = True
                elif "family" in prompt.lower() and "NO_TOOLS" in prompt:
                    value = "TOOLS: interaction,repository,workspace"
                elif schema:
                    raise AssertionError("Unexpected model schema: " + json.dumps(schema)[:500])
                else:
                    value = "The setting was processed; report is based on the native readback."
                if wrapped:
                    value = {"value": value}
                content = value if isinstance(value, str) else json.dumps(value)
                reply = json.dumps({"choices": [{"message": {"role": "assistant", "content": content}, "finish_reason": "stop"}],
                                    "usage": {"completion_tokens": 30}}).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(reply)))
                self.end_headers()
                self.wfile.write(reply)
            except Exception as error:
                errors.append(str(error))
                self.send_error(500, str(error))

    model = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Model)
    worker = threading.Thread(target=model.serve_forever, daemon=True)
    worker.start()
    ports = set()
    while len(ports) < 3:
        ports.add(port())
    daemon_port, web_port, mcp_port = sorted(ports)
    token = "fixture-" + uuid.uuid4().hex
    env = {**os.environ, "LLAMA_REVIEW_FIXTURE_TOKEN": token, "LLAMA_CACHE": str(root / "cache")}
    env.pop("OPENAI_API_KEY", None)
    config = {
        "model": {"backend": "http", "profile": "fixture"},
        "runtime": {"default_mode": "agent", "thinking_mode": "reflective", "context_size": 32768,
                    "n_predict": 1024, "max_reflection_rounds": 1, "max_plan_revisions": 1, "memory_learn": "off", "agent_trace": True},
        "stores": {name: {"backend": "cozo", "path": str(root / (name + ".db"))} for name in ("memory", "plan", "data")},
        "resources": {"blob_backend": "fs", "blob_root": str(root / "blobs"), "metadata_backend": "cozo", "metadata_db": str(root / "resources.db")},
        "tools": {"profile": "fixture", "capabilities": {"fixture.tools": tools}, "profiles": {"fixture": {
            "include_capabilities": ["fixture.tools"], "allow_network": False, "allow_policy_gated_writes": True,
            "operation_reviews": {"workspace.patch": "ask"}}}},
        "diagnostics": {"semantic_backend": "text"},
        "mcp": {"inbound": {"enabled": True, "listen": "127.0.0.1", "port": mcp_port, "agent_tools": True, "tokens": [{
            "id": "fixture", "token_env": "LLAMA_REVIEW_FIXTURE_TOKEN", "namespace": "web", "project": "fixture-default",
            "audience": "agent", "tool_profile": "fixture", "allow_writes": True, "allow_project_selection": True}]}},
        "jsonl": {"tcp": {"enabled": True, "listen": "127.0.0.1", "port": daemon_port}, "unix_socket": {"enabled": False}},
        "models": {"schema_version": 1, "directory": str(root / "models"), "bases": {"fixture": {
            "kind": "generation", "backend": "http", "endpoint": "http://127.0.0.1:" + str(model.server_port), "model_id": "fixture",
            "supports_json_schema": True, "supports_native_tool_calls": True, "load": "lazy",
            "generation": {"token_limit_parameter": "max_completion_tokens", "strict_json_schema": False}}},
            "profiles": {"fixture": {"base": "fixture", "context_size": 32768, "tool_output_format": "native", "load": "lazy"}},
            "routing": {"default_profile": "fixture"}},
    }
    (root / "config.json").write_text(json.dumps(config))
    base = "http://127.0.0.1:" + str(web_port)

    def start(name, command, listen):
        log = open(root / (name + ".log"), "wb")
        logs.append(log)
        process = subprocess.Popen(command, env=env, stdout=log, stderr=subprocess.STDOUT)
        processes.append(process)
        deadline = time.monotonic() + 30
        while True:
            try:
                with socket.create_connection(("127.0.0.1", listen), timeout=0.1):
                    return process
            except OSError:
                if process.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(name + " did not start; see " + str(root))
                time.sleep(0.05)

    def request(path, body=None):
        headers = {"Authorization": "Bearer " + token, "Content-Type": "application/json", "Origin": base}
        call = urllib.request.Request(base + path, headers=headers, data=None if body is None else json.dumps(body).encode())
        try:
            with urllib.request.urlopen(call, timeout=15) as result:
                return result.status, json.load(result)
        except urllib.error.HTTPError as error:
            return error.code, json.loads(error.read())

    def ok(path, body=None):
        status, value = request(path, body)
        assert status == 200, (path, status, value)
        return value

    def poll(endpoint, project, expected):
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            value = ok(endpoint, {"project_id": project, "operation": "get"})
            (root / "last-status.json").write_text(json.dumps(value, indent=2))
            if value["status"] in expected:
                return value
            assert value["status"] not in ("failed", "cancelled", "completed"), {
                "status": value["status"], "error": value.get("result", {}).get("error"), "artifacts": str(root)}
            time.sleep(0.05)
        raise AssertionError("Task did not reach " + str(expected))

    try:
        daemon_command = [args.daemon, "--config", str(root / "config.json")]
        daemon = start("daemon", daemon_command, daemon_port)
        start("web", [args.web, "--listen", "127.0.0.1", "--port", str(web_port), "--daemon-port", str(daemon_port),
                      "--web-bearer-token", token, "--daemon-authorization", "Bearer " + token], web_port)
        for scenario in ("approve", "reject", "cancel", "changed-source", "restart"):
            fixture = root / scenario
            fixture.mkdir()
            target = fixture / "settings.txt"
            target.write_bytes(b"language=unset\n")
            if args.group:
                (fixture / "second.txt").write_bytes(b"language=unset\n")
            project = ok("/api/v1/projects", {"name": scenario})["project"]["id"]
            sources = "/api/v1/projects/" + project + "/sources"
            proposal = ok(sources, {"operation": "propose", "source": {"name": scenario, "kind": "directory", "root": str(fixture), "writable": True}})
            ok(sources, {"operation": "approve", "proposal_id": proposal["proposal_id"], "expected_revision": proposal["revision"], "confirmed": True})
            chat = ok("/api/v1/chats", {"project_id": project, "session_id": "web-" + uuid.uuid4().hex, "title": scenario})["chat"]["id"]
            admitted = ok("/api/v1/turns", {"project_id": project, "session_id": chat, "turn_id": str(uuid.uuid4()),
                          "prompt": "Ask for a setting, prepare a reviewed change, and read it back.", "interactive": True})
            endpoint = "/api/v1/chats/" + chat + "/interactions"
            waiting = poll(endpoint, project, {"input_required"})
            assert waiting["interaction_origin"] == "native_question" and target.read_text() == "language=unset\n", waiting
            answer = {key: {"action": "accept", "content": {"setting": "language=Rust"}} for key in waiting["input_requests"]}
            ok(endpoint, {"project_id": project, "operation": "respond", "responses": answer})
            waiting = poll(endpoint, project, {"input_required"})
            assert waiting["interaction_origin"] == "policy_approval" and target.read_text() == "language=unset\n", waiting
            # Reattach uses the persisted task, without submitting another turn.
            assert ok(endpoint, {"project_id": project, "operation": "get"})["task_id"] == admitted["task_id"]
            presentation = next(iter(waiting["input_requests"].values()))["params"]["_meta"]["io.llama-agent/interaction"]
            fingerprint = presentation["fingerprint"]
            assert (args.group or presentation["operation"]["before"] == "language=unset\n" and presentation["operation"]["after"] == "language=Rust\n")
            if args.group:
                assert "settings.txt" in presentation["operation"]["before"] and "second.txt" in presentation["operation"]["before"]
                assert presentation["operation"]["before"].count("language=unset") == 2
                assert presentation["operation"]["after"].count("language=Rust") == 2
            if scenario == "restart":
                count = len(generations)
                daemon.terminate()
                daemon.wait(timeout=10)
                start("daemon-restarted", daemon_command, daemon_port)
                status, restored = request(endpoint, {"project_id": project, "operation": "get"})
                assert status == 409 or (status == 200 and restored["status"] in ("failed", "cancelled")), restored
                assert len(generations) == count and target.read_text() == "language=unset\n", "restart replayed pending work"
                print("restart: pending operation not replayed after Cozo restart", flush=True)
                continue
            forged = {key: {"action": "accept", "content": {"confirm": True}} for key in waiting["input_requests"]}
            assert request(endpoint, {"project_id": project, "operation": "respond", "responses": forged})[0] == 409
            review = {"project_id": project, "operation": "review", "fingerprint": fingerprint, "approved": scenario != "reject", "confirmed": True}
            assert request(endpoint, {**review, "fingerprint": "sha256:" + "0" * 64})[0] == 409
            if scenario == "cancel":
                ok(endpoint, {"project_id": project, "operation": "cancel"})
            else:
                if scenario == "changed-source":
                    target.write_text("language=externally-changed\n")
                ok(endpoint, review)
            finished = poll(endpoint, project, {"completed", "failed", "cancelled"})
            expected = "language=Rust\n" if scenario == "approve" else ("language=externally-changed\n" if scenario == "changed-source" else "language=unset\n")
            assert target.read_text() == expected, (scenario, finished)
            if args.group:
                assert (fixture / "second.txt").read_text() == ("language=Rust\n" if scenario == "approve" else "language=unset\n")
            if scenario == "approve":
                assert finished["status"] == "completed", {"status": finished["status"], "error": finished.get("result", {}).get("error")}
                before = target.stat().st_mtime_ns
                generation_count = len(generations)
                assert request(endpoint, review)[0] in (200, 409)
                assert target.stat().st_mtime_ns == before and len(generations) == generation_count, "duplicate approval replayed work"
            assert not errors, errors
            print(scenario + ": real native question/review/continuation passed", flush=True)
        print("PASS: real web + daemon + Cozo + native patch; only inference scripted. Logs: " + str(root), flush=True)
    finally:
        (root / "generations.json").write_text(json.dumps(generations, indent=2))
        for process in reversed(processes):
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        model.shutdown()
        model.server_close()
        worker.join(timeout=5)
        for log in logs:
            log.close()
        print("Review-chain artifacts: " + str(root), flush=True)


if __name__ == "__main__":
    main()
