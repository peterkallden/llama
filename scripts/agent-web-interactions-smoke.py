#!/usr/bin/env python3
"""Exercise the web interaction projection against a counted daemon fixture.

This proves HTTP scope/response wiring, not inference or policy approval.
"""
import argparse
import json
import socket
import socketserver
import subprocess
import threading
import time
import urllib.error
import urllib.request


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--web", required=True)
    args = parser.parse_args()
    records = {
        "project": {"kind": "project", "id": "p", "name": "Project"},
        "chat": {"kind": "chat", "id": "web-s", "project_id": "p", "title": "Chat"},
    }
    controls = []
    effects = 0
    snapshot = {"task_id": "task-fixture", "session_id": "web-s", "turn_id": "t",
                "status": "input_required", "interaction_revision": 1,
                "interaction_origin": "native_question", "input_requests": {"q": {}}}
    lock = threading.Lock()
    failures = []

    class Handler(socketserver.StreamRequestHandler):
        def send(self, value):
            self.wfile.write((json.dumps(value) + "\n").encode())
            self.wfile.flush()

        def handle(self):
            nonlocal effects
            try:
                self.send({"event": "ready"})
                auth = json.loads(self.rfile.readline())
                assert auth["authorization"] == "Bearer fixture-daemon"
                self.send({"ok": True})
                command = json.loads(self.rfile.readline())
                assert command["namespace_id"] == "web"
                with lock:
                    kind = command["command"]
                    if kind == "list_resources":
                        self.send({"ok": True, "resources": [
                            {"name": f"llama-agent-web-{v['kind']}-{v['id']}.json", "uri": k}
                            for k, v in records.items()]})
                    elif kind == "read_resource":
                        self.send({"ok": True, "content": json.dumps(records[command["uri"]])})
                    elif kind == "put_resource":
                        record = json.loads(command["text"])
                        records[record["kind"]] = record
                        self.send({"ok": True})
                    elif kind == "execute_tool":
                        assert command["tool_name"] == "_host.interactions"
                        assert command["session_id"] == "web-s" and command["project_id"] == "p"
                        control = command["arguments"]
                        controls.append(control)
                        if control["operation"] == "submit":
                            assert control["turn"]["turn_id"] == "t"
                            assert control["turn"]["namespace_id"] == "web"
                        elif control["operation"] == "respond":
                            if snapshot["interaction_origin"] == "policy_approval":
                                self.send({"ok": False, "tool": {"ok": False, "error": {"safe_summary": "Host review required"}}})
                                return
                            assert control["task_id"] == "task-fixture"
                            if snapshot["status"] == "input_required":
                                effects += 1
                                snapshot.update(status="completed", input_requests={}, result={"ok": True, "response": "Done"})
                        elif control["operation"] == "review":
                            assert not command["read_only_only"] and "confirmed" not in control
                            assert control["fingerprint"] == "sha256:" + "a" * 64 and control["approved"] is True
                            if snapshot["status"] == "input_required":
                                effects += 1
                                snapshot.update(status="completed", input_requests={}, result={"ok": True})
                        self.send({"ok": True, "tool": {"ok": True, "structured_content": snapshot}})
                    else:
                        raise AssertionError(f"Unexpected daemon command: {kind}")
            except Exception as error:
                failures.append(str(error))

    class Fixture(socketserver.ThreadingTCPServer):
        allow_reuse_address = True
        daemon_threads = True

    def free_port():
        with socket.socket() as candidate:
            candidate.bind(("127.0.0.1", 0))
            return candidate.getsockname()[1]

    with Fixture(("127.0.0.1", 0), Handler) as daemon:
        thread = threading.Thread(target=daemon.serve_forever, daemon=True)
        thread.start()
        port = free_port()
        process = subprocess.Popen([args.web, "--port", str(port), "--daemon-port", str(daemon.server_address[1]),
                                    "--web-bearer-token", "fixture-web", "--daemon-authorization", "Bearer fixture-daemon"],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        try:
            base = f"http://127.0.0.1:{port}"

            def request(path, body, token="fixture-web", origin=None):
                headers = {"Content-Type": "application/json", "Authorization": "Bearer " + token}
                if origin:
                    headers["Origin"] = origin
                req = urllib.request.Request(base + path, data=json.dumps(body).encode(), headers=headers)
                try:
                    with urllib.request.urlopen(req, timeout=5) as response:
                        return response.status, json.load(response)
                except urllib.error.HTTPError as error:
                    return error.code, json.load(error)

            deadline = time.monotonic() + 10
            while True:
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                        break
                except OSError:
                    if process.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError("Web fixture did not start")
                    time.sleep(0.02)
            status, admitted = request("/api/v1/turns", {"session_id": "web-s", "project_id": "p", "turn_id": "t",
                "prompt": "Choose language", "interactive": True, "submission_created_at_ms": int(time.time() * 1000)})
            assert status == 200 and admitted["task_id"] == "task-fixture", (status, admitted)
            assert records["chat"]["interaction_task_id"] == "task-fixture"
            endpoint = "/api/v1/chats/web-s/interactions"
            status, waiting = request(endpoint, {"project_id": "p", "operation": "get"})
            assert status == 200 and waiting["status"] == "input_required"
            before = len(controls)
            assert request(endpoint, {"project_id": "other", "operation": "get"})[0] == 403
            assert request(endpoint, {"project_id": "p", "operation": "get"}, token="wrong")[0] == 401
            assert request(endpoint, {"project_id": "p", "operation": "respond"}, origin="https://unrelated.invalid")[0] == 403
            assert len(controls) == before
            reply = {"project_id": "p", "operation": "respond", "responses": {"q": {"action": "accept", "content": {"language": "Rust"}}}}
            status, finished = request(endpoint, reply)
            assert status == 200 and finished["result"]["response"] == "Done"
            assert request(endpoint, reply)[0] == 200 and effects == 1
            snapshot.update(status="input_required", interaction_origin="policy_approval", input_requests={"review": {}})
            review = {"project_id": "p", "operation": "review", "fingerprint": "sha256:" + "a" * 64, "approved": True}
            assert request(endpoint, review)[0] == 400
            assert request(endpoint, reply)[0] == 409 and effects == 1
            review["confirmed"] = True
            assert request(endpoint, review)[0] == 200 and effects == 2
            assert request(endpoint, review)[0] == 200 and effects == 2
            assert not failures, failures
            print("Web assignment scope, reconnect, separate review and one effect per accepted operation passed")
        finally:
            process.terminate()
            try:
                process.communicate(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.communicate()
            daemon.shutdown()


if __name__ == "__main__":
    main()
