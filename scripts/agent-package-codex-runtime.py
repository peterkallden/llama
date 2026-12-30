#!/usr/bin/env python3
"""Stage a matched Linux daemon release and private Codex runtime configuration."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shlex
import shutil
import subprocess


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--build", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--model-config", type=Path, required=True)
    p.add_argument("--agent-root", type=Path, required=True)
    p.add_argument("--state-root", type=Path, required=True)
    p.add_argument("--credentials-file", type=Path, required=True)
    p.add_argument("--tool-config", type=Path)
    p.add_argument("--port", type=int, default=8092)
    p.add_argument("--namespace", default="local")
    p.add_argument("--project", default="llama-agent")
    args = p.parse_args()
    repo = Path(__file__).resolve().parents[1]
    build = args.build.resolve()
    stage = args.output.resolve()
    stage.mkdir(mode=0o700)
    for directory in ("bin", "lib", "config", "share/llama-agent"):
        (stage / directory).mkdir(parents=True, exist_ok=True)
    binary = build / "bin/llama-agent-daemon"
    dependencies = subprocess.check_output(["ldd", str(binary)], text=True)
    if "not found" in dependencies:
        raise RuntimeError("daemon has unresolved dependencies")
    identities = set()
    external = []
    for line in dependencies.splitlines():
        match = re.search(r"=>\s+(/\S+)\s+\(", line)
        if not match:
            continue
        library = Path(match[1])
        if library.is_relative_to(build):
            identities.add(library.resolve())
        elif str(library).startswith("/opt/cozo/"):
            external.append(library)
    shutil.copy2(binary, stage / "bin" / binary.name)
    for library in (build / "bin").glob("*.so*"):
        if library.resolve() not in identities:
            continue
        target = stage / "lib" / library.name
        if library.is_symlink():
            target.symlink_to(library.resolve().name)
        else:
            shutil.copy2(library, target)
    for library in external:
        shutil.copy2(library, stage / "lib" / library.name)
    shutil.copy2(repo / "scripts/agent-codex-runtime.sh", stage / "agent-codex-runtime.sh")
    (stage / "agent-codex-runtime.sh").chmod(0o755)
    shutil.copy2(repo / "docs/examples/llama-agent-codex-runtime.service", stage / "llama-agent-codex-runtime.service")
    shutil.copy2(repo / "docs/examples/agent-bootstrap-workflows-v1.json", stage / "share/llama-agent/agent-bootstrap-workflows-v1.json")
    source = json.loads(args.model_config.read_text())
    models = source["models"]
    models["profiles"]["luna"].update({"context_size": 32768, "tool_output_format": "compact_dsl"})
    root = args.agent_root.resolve()
    state = args.state_root.resolve()
    config = {"schema_version": 1, "model": source["model"], "models": models,
              "bootstrap": {"package": str(root / "codex-runtime-current/share/llama-agent/agent-bootstrap-workflows-v1.json")},
              "runtime": {"context_size": 32768, "n_predict": 2048, "n_threads": 8, "n_gpu_layers": 99,
                          "default_mode": "agent", "thinking_mode": "deliberate", "agent_plan": "auto", "agent_blueprint": "auto",
                          "memory_learn": "off", "agent_trace": True, "generation_trace": True,
                          "max_reflection_rounds": 2, "max_plan_revisions": 3, "max_research_iterations": 4, "max_continuations": 20},
              "stores": {name: {"backend": "cozo", "path": str(state / (name + ".cozo"))} for name in ("memory", "plan", "data")},
              "resources": {"blob_backend": "fs", "blob_root": str(state / "resources"), "metadata_backend": "cozo", "metadata_db": str(state / "resources.cozo")},
              "tools": {"profile": "all-configured", "repository_root": str(repo), "repository_namespace": args.namespace, "repository_project": args.project},
              "mcp": {"inbound": {"enabled": True, "listen": "127.0.0.1", "port": args.port, "path": "/mcp", "agent_tools": True,
                                  "max_result_bytes": 2097152, "tokens": [{"id": "codex-runtime", "token_env": "LLAMA_AGENT_CODEX_MCP_TOKEN",
                                  "audience": "llama-agent", "namespace": args.namespace, "project": args.project, "tool_profile": "all-configured", "allow_writes": True}]}},
              "limits": {"worker_count": 2, "inference_max_active": 1, "max_tool_rounds": 16, "tool_timeout_ms": 120000,
                         "max_turn_seconds": 840, "turn_timeout_ms": 840000}}
    if args.tool_config:
        tool_source=json.loads(args.tool_config.read_text())
        config["tools"]=tool_source["tools"]
        config["tools"].update({"profile":"all-configured","repository_root":str(repo),"repository_namespace":args.namespace,"repository_project":args.project})
        for section in ("sandbox", "diagnostics"):
            if section in tool_source:
                config[section] = tool_source[section]
        if "sandbox" in config:
            config["sandbox"]["workspace"] = {"root": str(state / "workspaces")}
        base=args.tool_config.resolve().parent
        for asset in base.iterdir():
            if asset.name==args.tool_config.name:continue
            if asset.is_dir():shutil.copytree(asset,stage/"config"/asset.name)
            elif asset.suffix==".json":shutil.copy2(asset,stage/"config"/asset.name)
        if config["tools"].get("include_dir"):
            config["tools"]["include_dir"]=str(root/"codex-runtime-current/config"/Path(config["tools"]["include_dir"]).name)
        for fragment in (stage/"config").rglob("*.json"):
            if fragment.parent==stage/"config":continue
            value=json.loads(fragment.read_text())
            if isinstance(value,dict) and isinstance(value.get("spec_path"),str):
                value["spec_path"]=str(root/"codex-runtime-current/config"/Path(value["spec_path"]).name)
                fragment.write_text(json.dumps(value,indent=2)+"\n")
        for provider in config["tools"].get("providers",[]):
            spec=provider.get("spec_path")
            if spec:
                shutil.copy2(base/spec,stage/"config"/Path(spec).name)
                provider["spec_path"]=str(root/"codex-runtime-current/config"/Path(spec).name)
    # Resolve all configured capabilities dynamically and retain existing host review.
    profiles = config["tools"].setdefault("profiles", {})
    reviews = {}
    for profile in profiles.values():
        for operation, mode in profile.get("operation_reviews", {}).items():
            if mode == "deny" or (mode == "ask" and reviews.get(operation) != "deny"):
                reviews[operation] = mode
    profiles["all-configured"] = {"allow_network": True,
        "allow_policy_gated_writes": True, "operation_reviews": reviews}
    config["jsonl"]={"unix_socket":{"enabled":True,"path":str(state/"agent.sock"),"mode":384}}
    config["runtime"]["n_gpu_layers"]=source.get("runtime",{}).get("n_gpu_layers",0)
    token = secrets.token_hex(32)
    target = stage / "config/agent-host-config-codex-runtime.json"
    target.write_text(json.dumps(config, indent=2) + "\n")
    target.chmod(0o600)
    env = stage / "config/codex-runtime.env"
    env.write_text("LLAMA_AGENT_CODEX_MCP_TOKEN=" + token + "\nLLAMA_AGENT_RUNTIME_CREDENTIALS_FILE=" + shlex.quote(str(args.credentials_file.resolve())) + "\n")
    env.chmod(0o600)
    environment = os.environ.copy()
    environment["LD_LIBRARY_PATH"] = str(stage / "lib")
    checked = subprocess.check_output(["ldd", str(stage / "bin/llama-agent-daemon")], env=environment, text=True)
    if "not found" in checked or str(build) in checked:
        raise RuntimeError("package depends on missing or build-tree libraries")
    (stage / "dependency-check.txt").write_text(checked)
    manifest = {"source_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=repo, text=True).strip(),
                "build": str(build), "created_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
                "files": {str(x.relative_to(stage)): hashlib.sha256(x.read_bytes()).hexdigest()
                          for x in stage.rglob("*") if x.is_file()}, "validation": {}}
    (stage / "build-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(json.dumps({"stage": str(stage), "libraries": len(list((stage / "lib").iterdir()))}))


if __name__ == "__main__":
    main()
