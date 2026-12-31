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
    p.add_argument("--skills-directory", action="append", default=[], metavar="ID=PATH")
    p.add_argument("--skills-exclude", action="append", default=[], metavar="ID=NAME")
    args = p.parse_args()
    repo = Path(__file__).resolve().parents[1]
    build = args.build.resolve()
    stage = args.output.resolve()
    stage.mkdir(mode=0o700)
    for directory in ("bin", "lib", "config", "share/llama-agent"):
        (stage / directory).mkdir(parents=True, exist_ok=True)
    binary = build / "bin/llama-agent-daemon"
    cache = (build / "CMakeCache.txt").read_text()
    if "LLAMA_AGENT_TOOLS_CLANG:BOOL=ON" not in cache:
        raise RuntimeError("Codex C++ runtime requires LLAMA_AGENT_TOOLS_CLANG=ON")
    if "LLAMA_AGENT_CODE_SYNTAX:BOOL=ON" not in cache:
        raise RuntimeError("Codex code evidence requires LLAMA_AGENT_CODE_SYNTAX=ON")
    binaries = [binary, build / "bin/llama-agent"]
    dependencies = ""
    for executable in binaries:
        dependencies += subprocess.check_output(["ldd", str(executable)], text=True)
    if "not found" in dependencies:
        raise RuntimeError("runtime executables have unresolved dependencies")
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
    for executable in binaries:
        shutil.copy2(executable, stage / "bin" / executable.name)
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
    shutil.copy2(repo / "scripts/agent-skills-convert.py", stage / "share/llama-agent/agent-skills-convert.py")
    shutil.copy2(repo / "scripts/agent-codex-cli.sh", stage / "agent-codex-cli.sh")
    (stage / "agent-codex-cli.sh").chmod(0o755)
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
        if tool_source.get("resources", {}).get("processor_policies"):
            config["resources"]["processor_policies"] = tool_source["resources"]["processor_policies"]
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
    exclusions = {}
    for entry in args.skills_exclude:
        identity, separator, name = entry.partition("=")
        if not separator or not identity or not re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", name) or len(name)>64 or name in exclusions.get(identity, []):
            raise RuntimeError("skills-exclude requires unique ID=NAME entries")
        exclusions.setdefault(identity, []).append(name)
    if exclusions and not args.skills_directory:
        raise RuntimeError("skills-exclude requires a corresponding skills-directory")
    if args.skills_directory:
        directories = []
        identities = set()
        for entry in args.skills_directory:
            identity, separator, directory = entry.partition("=")
            if not separator or not identity or identity in identities:
                raise RuntimeError("skills-directory must have a unique ID=PATH")
            directory = Path(directory).resolve(strict=True)
            if not directory.is_dir():
                raise RuntimeError("skills-directory path must be a directory")
            exclude = exclusions.get(identity, [])
            command = ["python3", str(repo / "scripts/agent-skills-convert.py"), str(directory), "--library", identity]
            for name in exclude:
                command += ["--exclude", name]
            subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
            item = {"id": identity, "path": str(directory), "level": "host"}
            if exclude:
                item["exclude"] = exclude
            directories.append(item)
            identities.add(identity)
        if set(exclusions) - identities:
            raise RuntimeError("skills-exclude references an unknown directory ID")
        config["skills"] = {"directories": directories}
    config["resources"].setdefault("processor_policies", {}).setdefault("pdf.text",
        {"execution": "local_preferred", "backend": "auto", "executable": "mutool"})
    defaults = json.loads((repo / "docs/examples/agent-host-config-codex-mcp-tools.json").read_text())
    policies = config["resources"].setdefault("processor_policies", {})
    for name in ("pdf.page_image", "ocr.tesseract", "docx.text"):
        policies.setdefault(name, defaults["resources"]["processor_policies"][name])
    sandbox = config.setdefault("sandbox", {})
    targets = sandbox.setdefault("development_targets", {})
    for system in ("cmake", "cargo", "dotnet"):
        targets.setdefault(system + "-lifecycle", {"lifecycle_system": system,
            "build_program": "python3",
            "build_arguments": ["/opt/llama-agent/agent-development-lifecycle.py"],
            "working_directory": "/workspace/source"})
    sandbox.setdefault("classes", {}).setdefault("skill-script", {
        "timeout_ms": 120000, "cpu_count": 2, "memory_bytes": 2147483648,
        "process_count": 256, "max_output_bytes": 65536, "max_input_resource_bytes": 33554432,
        "network": "none", "filesystem": "artifact_write", "allow_artifacts": True})
    script_profiles = sandbox.setdefault("script_profiles", {})
    script_profiles.setdefault("python", {"program": "python3", "arguments": ["-B"], "execution_class": "skill-script"})
    script_profiles.setdefault("bash", {"program": "/bin/bash", "arguments": [], "execution_class": "skill-script"})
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
    existing_env = root / "config/codex-runtime.env"
    token = secrets.token_hex(32)
    if existing_env.exists():
        token = next(line.split("=", 1)[1] for line in existing_env.read_text().splitlines()
                     if line.startswith("LLAMA_AGENT_CODEX_MCP_TOKEN="))
    target = stage / "config/agent-host-config-codex-runtime.json"
    target.write_text(json.dumps(config, indent=2) + "\n")
    target.chmod(0o600)
    env = stage / "config/codex-runtime.env"
    env.write_text("LLAMA_AGENT_CODEX_MCP_TOKEN=" + token + "\nLLAMA_AGENT_RUNTIME_CREDENTIALS_FILE=" + shlex.quote(str(args.credentials_file.resolve())) + "\n")
    with env.open("a") as output:
        output.write("LLAMA_AGENT_SKILLS_CONVERTER=" + shlex.quote(str(root / "codex-runtime-current/share/llama-agent/agent-skills-convert.py")) + "\n")
    env.chmod(0o600)
    environment = os.environ.copy()
    environment["LD_LIBRARY_PATH"] = str(stage / "lib")
    checked = ""
    for executable in binaries:
        checked += subprocess.check_output(["ldd", str(stage / "bin" / executable.name)], env=environment, text=True)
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
