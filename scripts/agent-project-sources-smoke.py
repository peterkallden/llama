#!/usr/bin/env python3
"""Real daemon/web/MCP source authority smoke. No model inference or external services."""
import argparse
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request


def port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--rust-analyzer", type=Path)
    parser.add_argument("--csharp-ls", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    build = args.build.resolve() / "bin"
    with tempfile.TemporaryDirectory(prefix="project-sources-smoke-") as temporary:
        root = Path(temporary)
        for name in ("a", "b"):
            (root / name).mkdir()
            (root / name / "file.txt").write_text("repository " + name.upper() + "\n")
        (root / "a/dependency.hpp").write_text("inline int dependency_helper() { return 42; }\n")
        (root / "a/.gitattributes").write_text("dependency.hpp linguist-vendored\nsource.cpp linguist-vendored=false\n")
        (root / "a/source.cpp").write_text('#include "dependency.hpp"\nint source_smoke_symbol() { return dependency_helper(); }\n')
        subprocess.run(["git", "init", "-q", str(root / "a")], check=True)
        database = root / "a/nonstandard-database.json"
        database.write_text(json.dumps([{"directory": str(root / "a"), "file": "source.cpp", "arguments": ["c++", "-c", "source.cpp"]}]))
        tcp, http, web = port(), port(), port()
        tokens = [{"id": name, "token_env": "SOURCE_SMOKE_" + name.upper(), "audience": "llama-agent",
                   "namespace": "web", "project": project, "tool_profile": "code-analysis" if name == "code" else "analysis",
                   "allow_writes": True, "allow_admin": True, "allow_project_selection": True}
                  for name, project in (("web", "seed"), ("mcp", "scope-mcp"), ("other", "scope-other"), ("code", "scope-mcp"))]
        config = {"schema_version": 1, "model": {"path": str(root / "unused.gguf")},
                  "tools": {"profile": "source-smoke", "capabilities": {"source.smoke": [
                      "project.sources.list", "project.sources.propose", "repository.read", "repository.search",
                      "code.inspect", "code.refresh", "code.symbols", "code.references", "code.calls", "code.impact", "code.change_impact", "code.contracts",
                      "graph.link.propose", "graph.find", "graph.search", "resource.read"]},
                      "profiles": {"source-smoke": {"include_capabilities": ["source.smoke"], "allow_policy_gated_writes": True}}},
                  "diagnostics": {"semantic_backend": "clangd"},
                  "stores": {"data": {"backend": "cozo", "path": str(root / "data.cozo")}},
                  "resources": {"blob_backend": "fs", "blob_root": str(root / "blobs"),
                                "metadata_backend": "cozo", "metadata_db": str(root / "resources.cozo")},
                  "jsonl": {"tcp": {"enabled": True, "listen": "127.0.0.1", "port": tcp}},
                  "mcp": {"inbound": {"enabled": True, "listen": "127.0.0.1", "port": http, "path": "/mcp", "tokens": tokens}}}
        language_sources = []
        if args.rust_analyzer:
            config["diagnostics"]["rust_analyzer_executable"] = str(args.rust_analyzer.resolve())
            directory = root / "rust"; directory.mkdir()
            (directory / "Cargo.toml").write_text('[package]\nname="transport_fixture"\nversion="0.1.0"\nedition="2021"\n[lib]\npath="lib.rs"\n')
            (directory / "lib.rs").write_text('mod caller;\npub fn lookup(value: i32) -> i32 {\n assert!(value > 0);\n if value < 0 { return 0; }\n value\n}\n')
            (directory / "caller.rs").write_text('pub fn first() -> i32 { crate::lookup(1) }\n')
            language_sources.append({"root": str(directory), "name": "Rust", "server": "rust-analyzer", "project_file": "Cargo.toml",
                                     "path": "lib.rs", "symbol": "lookup", "column": 8, "caller": "caller.rs"})
        if args.csharp_ls:
            config["diagnostics"]["csharp_ls_executable"] = str(args.csharp_ls.resolve())
            directory = root / "csharp"; directory.mkdir()
            (directory / "Fixture.csproj").write_text('<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><TargetFramework>net10.0</TargetFramework></PropertyGroup></Project>')
            (directory / "Lookup.cs").write_text('public static class Store {\n public static int Lookup(int value) {\n  System.Diagnostics.Debug.Assert(value > 0);\n  if (value < 0) { return 0; }\n  return value;\n }\n}\n')
            (directory / "Caller.cs").write_text('public static class Caller { public static int First() { return Store.Lookup(1); } }\n')
            language_sources.append({"root": str(directory), "name": "Csharp", "server": "csharp-ls", "project_file": "Fixture.csproj",
                                     "path": "Lookup.cs", "symbol": "Lookup", "column": 20, "caller": "Caller.cs"})
        path = root / "config.json"; path.write_text(json.dumps(config))
        environment = os.environ.copy()
        for entry in tokens:
            environment[entry["token_env"]] = entry["id"] + "-fixture-token"
        environment["SOURCE_SMOKE_WEB_AUTH"] = "Bearer web-fixture-token"
        environment["SOURCE_SMOKE_BROWSER"] = "browser-fixture-token"
        logs = []
        processes = []
        commands = []
        try:
            for name, command in (("daemon", [str(build / "llama-agent-daemon"), "--config", str(path)]),
                                  ("web", [str(build / "llama-agent-web"), "--port", str(web), "--daemon-port", str(tcp),
                                           "--daemon-authorization-env", "SOURCE_SMOKE_WEB_AUTH", "--web-bearer-token-env", "SOURCE_SMOKE_BROWSER"])):
                log = (args.output / (name + ".log")).open("w"); logs.append(log)
                commands.append(command)
                processes.append(subprocess.Popen(command, stdin=subprocess.PIPE, stdout=log, stderr=log, env=environment))

            def request(url, body=None, token="browser-fixture-token", headers=None):
                h = {"Content-Type": "application/json", "Authorization": "Bearer " + token}
                h.update(headers or {})
                req = urllib.request.Request(url, data=None if body is None else json.dumps(body).encode(), headers=h)
                try:
                    with urllib.request.urlopen(req, timeout=30) as response:
                        return response.status, json.load(response), response.headers
                except urllib.error.HTTPError as error:
                    return error.code, json.load(error), error.headers

            base = f"http://127.0.0.1:{web}/api/v1"
            for _ in range(100):
                if processes[0].poll() is not None: raise RuntimeError("daemon exited during startup")
                try:
                    if request(base + "/projects")[0] == 200: break
                except (OSError, ValueError): pass
                time.sleep(.2)
            else: raise RuntimeError("web did not become ready")
            status, value, _ = request(base + "/projects", {"name": "Source authority smoke"})
            assert status == 200, value
            project = value["project"]["id"]
            sources_url = base + "/projects/" + project + "/sources"
            status, proposal, _ = request(sources_url, {"operation": "propose", "source": {"name": "A", "root": str(root / "a"), "kind": "directory"}})
            assert status == 200, proposal
            approve = {"operation": "approve", "proposal_id": proposal["proposal_id"], "expected_revision": proposal["revision"]}
            assert request(sources_url, approve)[0] == 400, "approval without confirmation"
            assert request(sources_url, {**approve, "confirmed": True}, headers={"Origin": "https://unrelated.invalid"})[0] == 403, "cross-site approval"
            status, state, _ = request(sources_url, {**approve, "confirmed": True})
            assert status == 200, state
            source_a = state["sources"][0]["source_id"]
            assert request(sources_url, {**approve, "confirmed": True})[0] != 200, "approval replay"
            chat = request(base + "/chats", {"session_id": "web-source-smoke", "project_id": project, "title": "Source smoke"})[1]
            def read(source):
                return request(base + "/tools/call", {"session_id": "web-source-smoke", "project_id": project,
                    "tool_name": "repository.read", "arguments": {"path": "file.txt", "source_id": source}})
            status, value, _ = read(source_a)
            assert status == 200 and "repository A" in json.dumps(value), (chat, value)
            status, value, _ = request(sources_url, {"operation": "propose", "source": {"name": "B", "root": str(root / "b"), "kind": "directory"}})
            assert status == 200, value
            status, state, _ = request(sources_url, {"operation": "approve", "proposal_id": value["proposal_id"], "expected_revision": value["revision"], "confirmed": True})
            assert status == 200, state
            source_b = state["sources"][1]["source_id"]
            assert "repository B" in json.dumps(read(source_b)[1]), "source B selection"
            assert request(sources_url, {"operation": "remove", "source_id": source_a, "expected_revision": state["revision"], "confirmed": True})[0] == 200
            assert not read(source_a)[1].get("tool", {}).get("ok", False), "revoked source still usable"

            def daemon(command):
                with socket.create_connection(("127.0.0.1", tcp), timeout=30) as sock:
                    stream = sock.makefile("rwb")
                    ready = json.loads(stream.readline()); assert ready.get("event") == "ready", ready
                    def response():
                        while True:
                            value = json.loads(stream.readline())
                            if value.get("message_type") != "event": return value
                    stream.write(json.dumps({"authorization": "Bearer web-fixture-token"}).encode() + b"\n"); stream.flush()
                    authenticated = response(); assert authenticated.get("ok"), authenticated
                    stream.write(json.dumps(command).encode() + b"\n"); stream.flush()
                    return response()

            def admin(operation):
                value = daemon({"command": "execute_tool", "namespace_id": "web", "project_id": "scope-mcp", "session_id": "host-api",
                                "tool_name": "_host.project.sources", "arguments": operation})
                assert value.get("ok"), value
                return value["tool"]["structured_content"]
            proposed = admin({"operation": "propose", "source": {"name": "MCP A", "root": str(root / "a"), "kind": "directory",
                "profiles": [{"id": "debug", "compile_commands": str(database)}]}})
            approved = admin({"operation": "approve", "proposal_id": proposed["proposal_id"], "expected_revision": proposed["revision"]})
            mcp_source = approved["sources"][0]["source_id"]
            for token, allowed in (("mcp", True), ("other", False)):
                endpoint = f"http://127.0.0.1:{http}/mcp"
                _, value, headers = request(endpoint, {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                    "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "source-smoke", "version": "1"}}}, token + "-fixture-token")
                session_headers = {"Mcp-Session-Id": headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"}
                _, result, _ = request(endpoint, {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {
                    "name": "repository.read", "arguments": {"source_id": mcp_source, "path": "file.txt"}}}, token + "-fixture-token", session_headers)
                assert (not result["result"].get("isError", False)) == allowed, result
                if not allowed:
                    _, denied_resource, _ = request(endpoint, {"jsonrpc": "2.0", "id": 8, "method": "tools/call", "params": {
                        "name": "resource.read", "arguments": {"uri": raw_uri}}}, token + "-fixture-token", session_headers)
                    assert denied_resource["result"].get("isError", False), denied_resource
                    assert denied_resource["result"]["errorInfo"]["code"] == "tool.resource_read.unavailable", denied_resource
                if allowed:
                    def call_mcp(name, arguments):
                        _, reply, _ = request(endpoint, {"jsonrpc": "2.0", "id": 9, "method": "tools/call", "params": {
                            "name": name, "arguments": arguments}}, token + "-fixture-token", session_headers)
                        return reply["result"]
                    _, _, language_code_headers = request(endpoint, {"jsonrpc": "2.0", "id": 80, "method": "initialize", "params": {
                        "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "language-contracts", "version": "1"}}}, "code-fixture-token")
                    def call_code(name, arguments):
                        _, reply, _ = request(endpoint, {"jsonrpc": "2.0", "id": 81, "method": "tools/call", "params": {
                            "name": name, "arguments": arguments}}, "code-fixture-token",
                            {"Mcp-Session-Id": language_code_headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"})
                        return reply["result"]
                    for language in language_sources:
                        proposal = admin({"operation": "propose", "source": {"name": language["name"], "root": language["root"], "kind": "directory",
                            "profiles": [{"id": "language", "server": language["server"], "project_file": language["project_file"]}]}})
                        language_state = admin({"operation": "approve", "proposal_id": proposal["proposal_id"], "expected_revision": proposal["revision"]})
                        language["source_id"] = next(item["source_id"] for item in language_state["sources"] if item["name"] == language["name"])
                        arguments = {"source_id": language["source_id"], "analysis_profile": "language", "symbol": language["symbol"],
                                     "definition_path": language["path"], "definition_line": 2, "definition_column": language["column"]}
                        for _ in range(60):
                            reply = call_mcp("code.references", arguments)
                            if reply.get("isError", False):
                                if reply.get("errorInfo", {}).get("code") == "tool.code.changes_pending":
                                    assert not call_mcp("code.refresh", {"source_id": language["source_id"], "analysis_profile": "language"}).get("isError", False)
                                    continue
                                raise AssertionError(reply)
                            if language["caller"] in json.dumps(reply): break
                            time.sleep(.2)
                        else: raise AssertionError("language cross-file reference missing: " + language["server"])
                        location = {"source_id": language["source_id"], "analysis_profile": "language", "symbol": language["symbol"], "path_hint": language["path"], "line": 2, "column": language["column"]}
                        symbols = call_mcp("code.symbols", {"source_id": language["source_id"], "analysis_profile": "language", "symbol": language["symbol"], "path_hint": language["path"]})
                        assert not symbols.get("isError", False) and symbols["structuredContent"]["result"]["count"] > 0, symbols
                        calls = call_mcp("code.calls", {**location, "direction": "callers"})
                        assert not calls.get("isError", False) and language["caller"] in json.dumps(calls), calls
                        (args.output / (language["server"] + "-symbols.json")).write_text(json.dumps(symbols, indent=2))
                        (args.output / (language["server"] + "-calls.json")).write_text(json.dumps(calls, indent=2))
                        contracts = call_code("code.contracts", {"source_id": language["source_id"], "analysis_profile": "language",
                            "path": language["path"], "symbol": language["symbol"], "line": 2, "column": language["column"], "include_documentation": False})
                        assert not contracts.get("isError", False), contracts
                        view = contracts["structuredContent"]["result"]
                        assert view["syntax_analysis"]["status"] == "available", view
                        assert view["function_scope"]["provider"] == language["server"] + ".documentSymbol", view
                        assert len(view["validation_candidates"]) == 1 and len(view["assertion_candidates"]) == 1, view
                        (args.output / (language["server"] + "-http.json")).write_text(json.dumps({"references": reply, "contracts": contracts}, indent=2))
                    model_proposal = call_mcp("project.sources.propose", {"source": {"name": "MCP B", "root": str(root / "b"), "kind": "directory"}})
                    assert not model_proposal.get("isError", False), model_proposal
                    pending = model_proposal["structuredContent"]["result"]
                    forbidden = call_mcp("_host.project.sources", {"operation": "approve", "proposal_id": pending["proposal_id"],
                        "expected_revision": pending["revision"], "confirmed": True})
                    assert forbidden.get("isError", False), "model surface approved its own registration"
                    approved_b = admin({"operation": "approve", "proposal_id": pending["proposal_id"], "expected_revision": pending["revision"]})
                    mcp_b = next(item["source_id"] for item in approved_b["sources"] if item["name"] == "MCP B")
                    for selected_source in (mcp_source, mcp_b):
                        linked = call_mcp("graph.link.propose", {"source_id": selected_source,
                            "from": {"kind": "file", "name": "same-file", "path": "file.txt"},
                            "to": {"kind": "component", "name": "source-smoke"}, "relation": "belongs_to", "rationale": "source identity smoke"})
                        assert not linked.get("isError", False), linked
                    found = call_mcp("graph.find", {"query": "same-file"})
                    nodes = found["structuredContent"]["result"]["nodes"]
                    assert {node["project_source_id"] for node in nodes} == {mcp_source, mcp_b}, nodes
                    _, symbols, _ = request(endpoint, {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {
                        "name": "code.symbols", "arguments": {"source_id": mcp_source, "analysis_profile": "debug",
                            "symbol": "source_smoke_symbol", "path_hint": "source.cpp"}}}, token + "-fixture-token", session_headers)
                    assert not symbols["result"].get("isError", False), symbols
                    assert "source_smoke_symbol" in json.dumps(symbols), symbols
                    _, inspected, _ = request(endpoint, {"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {
                        "name": "code.inspect", "arguments": {"source_id": mcp_source, "analysis_profile": "debug", "path": "source.cpp"}}}, token + "-fixture-token", session_headers)
                    assert not inspected["result"].get("isError", False), inspected
                    detail = inspected["result"]["structuredContent"]["result"]
                    assert detail["source_in_database"] is True, detail
                    assert detail["index_status"]["coverage"] == "unknown", detail
                    assert detail["index_status"]["result_may_be_incomplete"] is True, detail
                    _, _, code_headers = request(endpoint, {"jsonrpc": "2.0", "id": 11, "method": "initialize", "params": {
                        "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "code-smoke", "version": "1"}}}, "code-fixture-token")
                    _, compact_reply, _ = request(endpoint, {"jsonrpc": "2.0", "id": 12, "method": "tools/call", "params": {
                        "name": "code.change_impact", "arguments": {"source_id": mcp_source, "analysis_profile": "debug",
                            "path": "source.cpp", "symbol": "source_smoke_symbol", "line": 2, "column": 5,
                            "max_depth": 1, "output_format": "compact_dsl"}}}, "code-fixture-token",
                        {"Mcp-Session-Id": code_headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"})
                    compact = compact_reply["result"]
                    assert not compact.get("isError", False), compact
                    compact_view = compact["structuredContent"]["result"]
                    assert compact_view["dsl"].startswith("result! code.change_impact\n"), compact_view
                    assert "symbol: F1" in compact_view["dsl"], compact_view
                    raw_uri = compact_view["resource_ref"]
                    raw_dsl_uri = compact_view["raw_dsl_ref"]
                    def read_resource(uri):
                        pieces, offset = [], 0
                        for _ in range(32):
                            reply = call_mcp("resource.read", {"uri": uri, "offset": offset, "max_bytes": 262144})
                            assert not reply.get("isError", False), reply
                            page = reply["structuredContent"]["result"]
                            pieces.append(page["content"])
                            if not page["range"]["has_more"]: return "".join(pieces)
                            offset = page["range"]["next_offset"]
                        raise AssertionError("resource exceeded smoke paging budget")
                    raw_text = read_resource(raw_uri)
                    raw = json.loads(raw_text)
                    compact_measurement = {"inline_json_bytes": len(raw_text.encode()),
                        "compact_result_bytes": len(json.dumps(compact_view).encode()),
                        "compact_dsl_bytes": len(compact_view["dsl"].encode())}
                    assert raw["schema"] == "code-change-impact.v1" and raw["evidence"], raw
                    assert any(node["path"] == "dependency.hpp" and node["role"] == "library"
                               for node in raw["presentation"]["symbols"]), raw
                    assert "dependency_helper" in read_resource(raw_dsl_uri)
                    (args.output / "compact-impact.json").write_text(json.dumps(compact_view, indent=2))
                    assert detail["provider_status"]["compile_commands_source"] == str(database), detail
                    assert Path(detail["compile_commands"]).name == "compile_commands.json", detail
                    database_contents = database.read_text()
                    database.unlink()
                    _, still_readable, _ = request(endpoint, {"jsonrpc": "2.0", "id": 5, "method": "tools/call", "params": {
                        "name": "repository.read", "arguments": {"source_id": mcp_source, "path": "file.txt"}}}, token + "-fixture-token", session_headers)
                    assert not still_readable["result"].get("isError", False), still_readable
                    _, unavailable, _ = request(endpoint, {"jsonrpc": "2.0", "id": 6, "method": "tools/call", "params": {
                        "name": "code.symbols", "arguments": {"source_id": mcp_source, "symbol": "source_smoke_symbol", "path_hint": "source.cpp"}}}, token + "-fixture-token", session_headers)
                    assert unavailable["result"].get("isError", False), unavailable


            # The same resource backend, not an in-memory registry, must restore authority.
            stopped = daemon({"command": "shutdown"})
            assert stopped.get("ok"), stopped
            processes[0].wait(timeout=15)
            if language_sources:
                messages = [{"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                    "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "language-smoke", "version": "1"}}}]
                for index, language in enumerate(language_sources, 2):
                    messages.append({"jsonrpc": "2.0", "id": index, "method": "tools/call", "params": {"name": "code.contracts", "arguments": {
                        "source_id": language["source_id"], "analysis_profile": "language", "path": language["path"], "symbol": language["symbol"],
                        "line": 2, "column": language["column"], "include_documentation": False}}})
                command = [str(build / "llama-agent-mcp-stdio-server"), "--config", str(path), "--tool-profile", "source-smoke",
                    "--memory-scope", "project", "--memory-namespace", "web", "--memory-project", "scope-mcp", "--backend", "cozo",
                    "--memory-db", str(root / "stdio-memory.cozo"), "--plan-backend", "cozo", "--plan-db", str(root / "stdio-plans.cozo"),
                    "--resource-blob-backend", "fs", "--resource-blob-root", str(root / "blobs"), "--resource-metadata-backend", "cozo",
                    "--resource-metadata-db", str(root / "resources.cozo")]
                completed = subprocess.run(command, input="".join(json.dumps(message) + "\n" for message in messages), text=True,
                    capture_output=True, timeout=180, env=environment)
                (args.output / "languages-stdio.log").write_text(completed.stderr)
                assert completed.returncode == 0, completed.stderr
                replies = [json.loads(line) for line in completed.stdout.splitlines() if line.startswith("{")]
                for index in range(2, 2 + len(language_sources)):
                    reply = next(item for item in replies if item.get("id") == index)
                    assert not reply.get("error") and not reply["result"].get("isError", False), reply
                    assert reply["result"]["structuredContent"]["result"]["syntax_analysis"]["status"] == "available", reply
                    assert reply["result"]["structuredContent"]["result"]["function_scope"]["provider"] == language_sources[index - 2]["server"] + ".documentSymbol", reply
                (args.output / "languages-stdio.json").write_text(json.dumps(replies, indent=2))
            processes[0] = subprocess.Popen(commands[0], stdin=subprocess.PIPE, stdout=logs[0], stderr=logs[0], env=environment)
            for _ in range(100):
                if processes[0].poll() is not None: raise RuntimeError(f"daemon failed to restart: exit={processes[0].returncode}")
                try:
                    status, restored, _ = request(sources_url)
                    if status == 200:
                        assert [entry["source_id"] for entry in restored["sources"]] == [source_b], restored
                        break
                except OSError: pass
                time.sleep(.2)
            else: raise RuntimeError("source registry did not restore")
            assert "repository B" in json.dumps(read(source_b)[1]), "restored source not usable"
            endpoint = f"http://127.0.0.1:{http}/mcp"
            _, _, headers = request(endpoint, {"jsonrpc": "2.0", "id": 10, "method": "initialize", "params": {
                "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "source-smoke-restart", "version": "1"}}}, "mcp-fixture-token")
            restored_headers = {"Mcp-Session-Id": headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"}
            _, restored_graph, _ = request(endpoint, {"jsonrpc": "2.0", "id": 11, "method": "tools/call", "params": {
                "name": "graph.find", "arguments": {"query": "same-file"}}}, "mcp-fixture-token", restored_headers)
            restored_nodes = restored_graph["result"]["structuredContent"]["result"]["nodes"]
            assert {node["project_source_id"] for node in restored_nodes} == {mcp_source, mcp_b}, restored_nodes
            if language_sources:
                _, _, restart_headers = request(endpoint, {"jsonrpc": "2.0", "id": 90, "method": "initialize", "params": {
                    "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "language-restart", "version": "1"}}}, "code-fixture-token")
                restarted = []
                for language in language_sources:
                    _, reply, _ = request(endpoint, {"jsonrpc": "2.0", "id": 91, "method": "tools/call", "params": {
                        "name": "code.contracts", "arguments": {"source_id": language["source_id"], "analysis_profile": "language",
                        "path": language["path"], "symbol": language["symbol"], "line": 2, "column": language["column"], "include_documentation": False}}},
                        "code-fixture-token", {"Mcp-Session-Id": restart_headers["Mcp-Session-Id"], "MCP-Protocol-Version": "2025-06-18"})
                    assert not reply["result"].get("isError", False), reply
                    assert reply["result"]["structuredContent"]["result"]["syntax_analysis"]["matches_collected_source"] is True, reply
                    assert reply["result"]["structuredContent"]["result"]["function_scope"]["provider"] == language["server"] + ".documentSymbol", reply
                    restarted.append(reply)
                (args.output / "languages-after-restart.json").write_text(json.dumps(restarted, indent=2))

            stopped = daemon({"command": "shutdown"}); assert stopped.get("ok"), stopped
            processes[0].wait(timeout=15)
            database.write_text(database_contents)
            stdio_messages = [
                {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {},
                    "clientInfo": {"name": "source-stdio-smoke", "version": "1"}}},
                {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "repository.read", "arguments": {
                    "source_id": mcp_b, "path": "file.txt"}}},
                {"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "project.sources.list", "arguments": {}}}]
            stdio = subprocess.run([str(build / "llama-agent-mcp-stdio-server"), "--config", str(path),
                "--memory-namespace", "web", "--memory-project", "scope-mcp"],
                input="".join(json.dumps(message) + "\n" for message in stdio_messages), text=True,
                capture_output=True, env=environment, timeout=45)
            (args.output / "stdio.stdout.jsonl").write_text(stdio.stdout)
            (args.output / "stdio.log").write_text(stdio.stderr)
            assert stdio.returncode == 0, stdio.stderr
            stdio_results = [json.loads(line) for line in stdio.stdout.splitlines() if line.startswith("{")]
            stdio_read = next(value for value in stdio_results if value.get("id") == 2)
            assert not stdio_read["result"].get("isError", False) and "repository B" in json.dumps(stdio_read), stdio_read
            stdio_inventory = next(value for value in stdio_results if value.get("id") == 3)
            assert not stdio_inventory["result"].get("isError", False), stdio_inventory
            summary = {"status": "passed", "model_inference": False, "language_servers": [item["server"] for item in language_sources], "compact_measurement": compact_measurement,
                       "checks": ["web proposal and exact approval", "confirmation and origin rejection", "stale approval rejection",
                                  "two sources with identical relative paths", "revocation", "host API approval", "MCP project isolation", "real clangd with a nonstandard database filename", "index failure preserves file access and fails semantic queries explicitly", "Cozo-backed source authority survives daemon restart", "MCP proposal cannot self-approve", "distinct graph identities survive Cozo reload", "stdio MCP resolves the same approved project source", "stdio exits cleanly after starting background source indexing", "shared compact DSL preserves full readable evidence and dependency metadata", "cross-project evidence resource access denied", "index status preserves unknown coverage"]}
            (args.output / "result.json").write_text(json.dumps(summary, indent=2) + "\n")
            print(json.dumps(summary))
        finally:
            for process in reversed(processes):
                process.terminate()
                try: process.wait(timeout=10)
                except subprocess.TimeoutExpired: process.kill(); process.wait()
            for log in logs: log.close()


if __name__ == "__main__":
    main()
