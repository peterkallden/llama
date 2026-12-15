#!/usr/bin/env python3
"""Isolated stdio/HTTP legacy+modern Skills smoke, persisted Cozo receipts, no model."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import socket
from agent_smoke_support import readline_with_timeout
import subprocess
import tempfile
import time
import urllib.error
import urllib.request


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--binary-dir", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    binaries = (args.binary_dir or args.build / "bin").resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    checks = []
    with tempfile.TemporaryDirectory(prefix="mcp-skills-smoke-") as temporary:
        root = Path(temporary)
        subprocess.run([str(binaries / "test-agent-mcp-skills"), "--seed", str(root)], check=True,
                       stdout=(args.output / "seed.txt").open("w"))
        config = {"schema_version": 1, "tools": {"profile": "minimal"}, "bootstrap": {"libraries": [
            {"id": "fixture", "package": str(root / "package.json"), "level": "project", "namespace_id": "test", "project_id": "allowed"}]}}
        config_path = root / "config.json"
        config_path.write_text(json.dumps(config))
        base = [str(binaries / "llama-agent-mcp-stdio-server"), "--config", str(config_path),
                "--backend", "cozo", "--memory-db", str(root / "memories.cozo"),
                "--plan-backend", "cozo", "--plan-db", str(root / "plans.cozo"),
                "--resource-blob-backend", "fs", "--resource-blob-root", str(root / "blobs"),
                "--resource-metadata-backend", "cozo", "--resource-metadata-db", str(root / "resources.cozo"),
                "--memory-namespace", "test", "--memory-project", "allowed"]
        def message(method, params=None, modern=True):
            params = dict(params or {})
            if modern:
                params["_meta"] = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
                    "io.modelcontextprotocol/clientCapabilities": {"extensions": {"io.modelcontextprotocol/skills": {}}}}
            return {"jsonrpc": "2.0", "id": 1, "method": method, "params": params}
        def verify_entry(entry, read):
            for file in entry["resources"]:
                content = read(file["uri"])["contents"][0]["text"].encode()
                assert file["size"] == len(content)
                assert file["digest"] == "sha256:" + hashlib.sha256(content).hexdigest()
        for iteration, project in enumerate(("allowed", "other", "allowed")):
            command = base + ["--memory-project", project]
            with (args.output / f"stdio-{iteration}.log").open("w") as log:
                process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log, text=True)
                def stdio(method, params=None, modern=True):
                    process.stdin.write(json.dumps(message(method, params, modern)) + "\n")
                    process.stdin.flush()
                    reply = json.loads(readline_with_timeout(process.stdout))
                    assert "error" not in reply, reply
                    return reply["result"]
                try:
                    discovery = stdio("server/discover")
                    assert discovery["capabilities"]["extensions"]["io.modelcontextprotocol/skills"]["directoryRead"] is False
                    listing = stdio("skills/list")
                    assert len(listing["skills"]) == (1 if project == "allowed" else 0), listing
                    if project == "allowed":
                        entry = listing["skills"][0]
                        assert stdio("skills/get", {"uri": entry["uri"]})["skill"] == entry
                        verify_entry(entry, lambda uri: stdio("resources/read", {"uri": uri}))
                        stdio("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                            "clientInfo": {"name": "fixture", "version": "1"}}, False)
                        legacy = stdio("resources/list", modern=False)
                        assert entry["uri"] in [resource["uri"] for resource in legacy["resources"]]
                        assert "resultType" not in legacy
                        verify_entry(entry, lambda uri: stdio("resources/read", {"uri": uri}, False))
                        # Revoke the library while the server is alive. Old URI must fail closed.
                        config["bootstrap"]["libraries"] = []
                        config_path.write_text(json.dumps(config))
                        assert not stdio("skills/list")["skills"]
                        process.stdin.write(json.dumps(message("resources/read", {"uri": entry["uri"]})) + "\n")
                        process.stdin.flush()
                        assert "error" in json.loads(process.stdout.readline())
                        config["bootstrap"]["libraries"] = [{"id": "fixture", "package": str(root / "package.json"),
                            "level": "project", "namespace_id": "test", "project_id": "allowed"}]
                        config_path.write_text(json.dumps(config))
                    checks.append(f"stdio {project} restart {iteration}: scope, manifest and legacy reads passed")
                finally:
                    process.stdin.close()
                    process.wait(timeout=20)
                    assert process.returncode == 0
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0)); port = sock.getsockname()[1]
        environment = os.environ.copy(); environment["MCP_SKILLS_SMOKE_TOKEN"] = "fixture-only-token"
        with (args.output / "http.log").open("w") as log:
            process = subprocess.Popen(base + ["--http-port", str(port), "--http-token-env", "MCP_SKILLS_SMOKE_TOKEN"],
                                       env=environment, stdout=log, stderr=log)
            endpoint = f"http://127.0.0.1:{port}/mcp"
            def http(method, params=None, modern=True, extra=None, extension=True):
                headers = {"Authorization": "Bearer fixture-only-token", "Content-Type": "application/json",
                           "Accept": "application/json, text/event-stream"}
                if modern:
                    headers.update({"MCP-Protocol-Version": "2026-07-28", "Mcp-Method": method})
                    if method == "resources/read": headers["Mcp-Name"] = params["uri"]
                headers.update(extra or {})
                payload = message(method, params, modern)
                if modern and not extension:
                    payload["params"]["_meta"]["io.modelcontextprotocol/clientCapabilities"] = {}
                request = urllib.request.Request(endpoint, json.dumps(payload).encode(), headers)
                try:
                    with urllib.request.urlopen(request, timeout=20) as response:
                        return response.status, json.load(response), dict(response.headers)
                except urllib.error.HTTPError as error:
                    return error.code, json.load(error), dict(error.headers)
            try:
                for _ in range(100):
                    try:
                        status, discovery, headers = http("server/discover")
                        break
                    except (ConnectionError, urllib.error.URLError): time.sleep(0.1)
                else: raise AssertionError("HTTP startup timed out")
                assert status == 200 and "Mcp-Session-Id" not in headers
                status, missing_capability, _ = http("skills/list", extension=False)
                assert status == 400 and missing_capability["error"]["code"] == -32021
                _, listing, _ = http("skills/list")
                entry = listing["result"]["skills"][0]
                verify_entry(entry, lambda uri: http("resources/read", {"uri": uri})[1]["result"])
                status, initialized, headers = http("initialize", {"protocolVersion": "2025-06-18"}, False)
                assert status == 200, initialized
                session = {"Mcp-Session-Id": headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"}
                _, legacy, _ = http("resources/read", {"uri": entry["uri"]}, False, session)
                assert "resultType" not in legacy["result"]
                encoded = "=?base64?" + base64.b64encode(entry["uri"].encode()).decode() + "?="
                status, encoded_read, _ = http("resources/read", {"uri": entry["uri"]}, extra={"Mcp-Name": encoded})
                assert status == 200 and encoded_read["result"]["contents"]
                status, mismatch, _ = http("resources/read", {"uri": entry["uri"]}, extra={"Mcp-Name": "wrong"})
                assert status == 400 and mismatch["error"]["code"] == -32020
                checks.append("HTTP modern stateless + legacy session reads, digests and header validation passed")
            finally:
                process.terminate(); process.wait(timeout=20)
        # Exercise the daemon adapter with two authenticated project policies, then restart it.
        for iteration in range(2):
            with socket.socket() as sock:
                sock.bind(("127.0.0.1", 0)); daemon_port = sock.getsockname()[1]
            daemon_config = dict(config)
            daemon_config.update({"model": {"path": str(root / "unused.gguf")},
                "stores": {"memory": {"backend": "cozo", "path": str(root / "memories.cozo")},
                    "plan": {"backend": "cozo", "path": str(root / "plans.cozo")}},
                "resources": {"blob_backend": "fs", "blob_root": str(root / "blobs"),
                    "metadata_backend": "cozo", "metadata_db": str(root / "resources.cozo")},
                "mcp": {"inbound": {"enabled": True, "listen": "127.0.0.1", "port": daemon_port,
                    "tokens": [{"id": "allowed", "token_env": "MCP_SKILLS_SMOKE_TOKEN", "audience": "llama-agent",
                        "namespace": "test", "project": "allowed", "tool_profile": "minimal"},
                        {"id": "other", "token_env": "MCP_SKILLS_OTHER_TOKEN", "audience": "llama-agent",
                        "namespace": "test", "project": "other", "tool_profile": "minimal"}]}}})
            daemon_path = root / "daemon.json"; daemon_path.write_text(json.dumps(daemon_config))
            environment["MCP_SKILLS_OTHER_TOKEN"] = "other-project-token"
            endpoint = f"http://127.0.0.1:{daemon_port}/mcp"
            with (args.output / f"daemon-{iteration}.log").open("w") as log:
                process = subprocess.Popen([str(binaries / "llama-agent-daemon"), "--config", str(daemon_path)],
                    env=environment, stdin=subprocess.PIPE, stdout=log, stderr=log)
                try:
                    for _ in range(100):
                        assert process.poll() is None, "daemon startup failed; inspect daemon log"
                        try:
                            status, discovery, _ = http("server/discover")
                            break
                        except (ConnectionError, urllib.error.URLError): time.sleep(0.1)
                    else: raise AssertionError("daemon HTTP startup timed out")
                    assert status == 200, discovery
                    _, listing, _ = http("skills/list")
                    entry = listing["result"]["skills"][0]
                    verify_entry(entry, lambda uri: http("resources/read", {"uri": uri})[1]["result"])
                    other = {"Authorization": "Bearer other-project-token"}
                    _, denied, _ = http("skills/list", {"namespace_id": "test", "project_id": "allowed"}, extra=other)
                    assert not denied["result"]["skills"], denied
                    _, denied, _ = http("resources/read", {"uri": entry["uri"]}, extra=other)
                    assert "error" in denied, denied
                    _, legacy, headers = http("initialize", {"protocolVersion": "2025-06-18"}, False, other)
                    session = dict(other, **{"Mcp-Session-Id": headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"})
                    _, denied, _ = http("resources/read", {"uri": entry["uri"]}, False, session)
                    assert "error" in denied, denied
                    checks.append(f"daemon restart {iteration}: verified snapshot and both protocol generations isolate projects")
                finally:
                    process.terminate(); process.wait(timeout=20)
    (args.output / "summary.json").write_text(json.dumps({"checks": checks, "model_inference": False}, indent=2) + "\n")
    print("\n".join(checks))


if __name__ == "__main__":
    main()
