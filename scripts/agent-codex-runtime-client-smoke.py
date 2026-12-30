#!/usr/bin/env python3
"""Exercise real Codex resource discovery and agent delegation, with no tool simulation."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import tomllib


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--url", required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--token-env", default="LLAMA_AGENT_CODEX_MCP_TOKEN")
    p.add_argument("--codex", default=shutil.which("codex"))
    args = p.parse_args()
    if not args.codex or not os.environ.get(args.token_env):
        raise RuntimeError("Codex executable and the referenced token are required")
    args.output.mkdir(parents=True, exist_ok=True)
    configured = tomllib.loads((Path.home() / ".codex/config.toml").read_text())
    model = configured.get("model")
    if not model:
        raise RuntimeError("Use the user's configured Codex model; none was configured")
    prompt = '''Use only the llama-agent-runtime MCP connection for this integration check. Do not use shell, web search, or filesystem tools.
List its MCP resources and find the log-analysis-v1 method Skill. Read that Skill through MCP resources/read.
Then call its delegate_task once, using the exact blueprint_ref from that Skill and thinking_mode deliberate.
Task to delegate: Inspect tests/fixtures/log-records/java.log using the Java multiline parser. Find Connection refused. Read the full original stacktrace using its record reference. Report its exact file/line range, distinguish the failed dispatch from whether a later retry succeeded, and disclose provisional coverage.
Report the actual returned answer, selected method, plan ID, and the returned plan overview's completeness. A tool or method being unavailable is a failure; do not pretend you executed it.'''
    with tempfile.TemporaryDirectory(prefix="codex-runtime-client-") as temporary:
        key = "mcp_servers.llama-agent-runtime"
        command = [args.codex, "exec", "--ignore-user-config", "--ephemeral", "--model", model,
                   "--sandbox", "read-only", "--json", "--skip-git-repo-check", "--cd", temporary,
                   "-c", key + ".url=" + json.dumps(args.url),
                   "-c", key + ".bearer_token_env_var=" + json.dumps(args.token_env),
                   "-c", key + ".startup_timeout_sec=180", "-c", key + ".tool_timeout_sec=900",
                   "-c", 'model_reasoning_effort="low"', "-c", "project_doc_max_bytes=0",
                   "-o", str(args.output.resolve() / "answer.txt"), prompt]
        with (args.output / "codex-events.jsonl").open("w") as events, (args.output / "codex.stderr.log").open("w") as errors:
            completed = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=events, stderr=errors,
                                       env=os.environ.copy(), timeout=1000)
    calls = []
    for line in (args.output / "codex-events.jsonl").read_text().splitlines():
        try:
            value = json.loads(line)
        except ValueError:
            continue
        item = value.get("item", {})
        if value.get("type") == "item.completed" and item.get("type") == "mcp_tool_call":
            calls.append(item)
    (args.output / "calls.json").write_text(json.dumps(calls, indent=2) + "\n")
    delegated = [x for x in calls if x.get("server") == "llama-agent-runtime" and x.get("tool") == "delegate_task"]
    if completed.returncode or len(delegated) != 1 or delegated[0].get("error"):
        raise RuntimeError("Codex did not complete the required delegation; inspect client artifacts")
    payload = delegated[0].get("result", {}).get("structured_content", {})
    if not payload.get("plan") or not payload.get("plan_id") or not payload.get("method", {}).get("workflow_ref", "").startswith("workflow://logs/"):
        raise RuntimeError("Actual Codex tool result lacks the workflow and owned plan")
    report = {"passed": True, "codex_model": model, "delegate_calls": 1,
              "plan_id": payload["plan_id"], "workflow": payload["method"]["workflow_ref"],
              "plan_complete": payload["plan"]["complete"]}
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
