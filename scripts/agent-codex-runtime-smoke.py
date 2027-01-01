#!/usr/bin/env python3
"""Check real daemon method discovery/delegation. Credentials stay in the environment."""
import argparse
import json
import os
from pathlib import Path
import time
import urllib.error
import urllib.request


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--url", required=True)
    parser.add_argument("--token-env", default="LLAMA_AGENT_CODEX_MCP_TOKEN")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--delegate", action="store_true")
    parser.add_argument("--modern-task", action="store_true")
    parser.add_argument("--blueprint-ref", default="bootstrap.default:log-analysis-v1")
    parser.add_argument("--task", help="Override the delegated fixture assignment")
    parser.add_argument("--expected-response", default="Connection refused")
    parser.add_argument("--expected-workflow", default="workflow://logs/")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    token = os.environ[args.token_env]
    sequence = 0
    session = None
    trace = (args.output / "protocol.jsonl").open("w")

    def rpc(method, params=None, modern=True):
        nonlocal sequence, session
        sequence += 1
        params = dict(params or {})
        headers = {"Content-Type": "application/json", "Authorization": "Bearer " + token,
                   "Accept": "application/json, text/event-stream"}
        if modern:
            params["_meta"] = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
                               "io.modelcontextprotocol/clientCapabilities": {"extensions": {
                                   "io.modelcontextprotocol/skills": {}, "io.modelcontextprotocol/tasks": {}}}}
            headers.update({"MCP-Protocol-Version": "2026-07-28", "Mcp-Method": method})
            if method == "tools/call":
                headers["Mcp-Name"] = params["name"]
            if method == "resources/read":
                headers["Mcp-Name"] = params["uri"]
            if method.startswith("tasks/"):
                headers["Mcp-Name"] = params["taskId"]
        elif session:
            headers.update({"MCP-Protocol-Version": "2025-11-25", "Mcp-Session-Id": session})
        message = {"jsonrpc": "2.0", "id": sequence, "method": method, "params": params}
        request = urllib.request.Request(args.url, json.dumps(message).encode(), headers)
        try:
            response = urllib.request.urlopen(request, timeout=900)
        except urllib.error.HTTPError as error:
            response = error
        with response:
            value = json.load(response)
            if response.headers.get("Mcp-Session-Id"):
                session = response.headers["Mcp-Session-Id"]
        trace.write(json.dumps({"request": message, "response": value}) + "\n")
        trace.flush()
        return value

    def require(condition, message):
        if not condition:
            raise RuntimeError(message)

    discovery = rpc("server/discover")
    require("io.modelcontextprotocol/tasks" in discovery["result"]["capabilities"]["extensions"], "Tasks not ready")
    methods = []
    params = {}
    while True:
        page = rpc("skills/list", params)["result"]
        methods.extend(page["skills"])
        if not page.get("nextCursor"):
            break
        params = {"cursor": page["nextCursor"]}
    target = next(item for item in methods if item["frontmatter"]["name"].startswith(args.blueprint_ref.split(":")[-1]+"-"))
    root = target["uri"]
    skill = rpc("resources/read", {"uri": root})["result"]["contents"][0]["text"]
    require(args.blueprint_ref in skill and "blueprint_ref" in skill, "method execution contract absent")
    rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": {},
                       "clientInfo": {"name": "codex-runtime-smoke", "version": "1"}}, False)
    legacy = rpc("resources/list", modern=False)
    require(root in {item["uri"] for item in legacy["result"]["resources"]}, "legacy clients cannot discover method")
    require(rpc("resources/read", {"uri": root}, False)["result"]["contents"][0]["text"] == skill, "legacy method differs")
    rejected = rpc("tools/call", {"name": "delegate_task", "arguments": {
        "task": "Do not run", "blueprint_ref": "bootstrap.default:invented"}})
    require("error" in rejected or rejected.get("result", {}).get("isError"), "unknown method admitted")
    report = {"methods": len(methods), "legacy_method_read": True, "unknown_method_rejected": True}
    if args.delegate:
        arguments = {"blueprint_ref": args.blueprint_ref, "thinking_mode": "deliberate",
                     "task": 'Inspect tests/fixtures/log-records/java.log using the Java parser. Find "Connection refused", read its complete original stacktrace using its record reference, and report exact file and line range. Distinguish the failed dispatch from whether a later retry succeeded; disclose provisional coverage.'}
        if args.task: arguments["task"]=args.task
        started = rpc("tools/call", {"name": "delegate_task", "arguments": arguments}, args.modern_task)
        require("result" in started, str(started))
        result = started["result"]
        if args.modern_task:
            require(result.get("resultType") == "task", "no durable task handle")
            task_id = result["taskId"]
            deadline = time.monotonic() + 840
            while time.monotonic() < deadline:
                task = rpc("tasks/get", {"taskId": task_id})["result"]
                if task["status"] in ("completed", "failed", "cancelled"):
                    require(task["status"] == "completed", str(task))
                    result = task["result"]
                    break
                time.sleep(0.5)
            else:
                raise TimeoutError("delegation did not finish")
            report["task_id"] = task_id
        if isinstance(result.get("structuredContent"), dict):
            (args.output / "assignment.json").write_text(json.dumps(result["structuredContent"], indent=2) + "\n")
        require(not result.get("isError"), str(result))
        payload = result["structuredContent"]
        require(payload.get("plan_id") and payload.get("plan"), "bounded assignment plan absent")
        require(args.expected_response in payload["response"], "expected fixture result absent")
        require(payload.get("method",{}).get("workflow_ref","").startswith(args.expected_workflow), "requested workflow did not execute")
        report.update({"delegated": True, "plan_id": payload["plan_id"], "bounded_plan_bytes": len(json.dumps(payload["plan"]))})
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report))
    trace.close()


if __name__ == "__main__":
    main()
