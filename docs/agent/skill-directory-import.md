# External skill directory imports

The host can convert Agent Skills into its existing template-library packages.
Conversion is deterministic and does not execute imported scripts. The converter
requires Python 3 and PyYAML. It validates metadata, preserves source files and
licenses, and includes all file hashes in the package revision. Long instruction
bodies are split into ordered procedures without truncation.

```json
{
  "skills": {
    "directories": [
      {"id": "external-methods", "path": "./external-skills", "level": "host"}
    ]
  }
}
```

Paths in configuration are relative to the configuration file. A directory can
be a skill containing SKILL.md, or contain immediate skill directories. The
repeatable daemon flag `--agent-skills-dir ID=PATH` provides the equivalent host
library configuration. It rejects duplicate IDs, including collisions with
ordinary bootstrap libraries.

Before importing, use the existing agent CLI's administrative commands:

```
llama-agent --agent-skills-check ./external-skills
llama-agent --agent-skills-convert ./external-skills --agent-export methods.json
```

Neither command opens daemon databases or needs an inference model. The exported
schema-v3 package can be inspected and uses the ordinary package importer.
`LLAMA_AGENT_SKILLS_PYTHON` and `LLAMA_AGENT_SKILLS_CONVERTER` are host deployment
overrides for the interpreter and converter path. They are never model inputs.
Conversion uses an argument vector without a shell, with bounded output and time.

At daemon startup, changed content creates a new immutable library revision.
Unchanged content reuses the existing import. Method discovery reads only the
verified startup receipt; it does not rerun conversion or inspect mutable source
files. Update the external checkout separately and restart to import changes.
Invalid configured input fails startup instead of silently selecting old content.

Directory import alone does not grant script execution. Package-file reads and
sandbox script bindings must be supplied by the corresponding host capabilities.

## Files and sandboxed scripts

Imported methods retain their original file closure. MCP publishes it under
`source/`, preserving relative references and binary bytes. The generated method
generated skill instructions supply the exact `skill_version`. The native tools are:

- `skill.files`: list paths, sizes, hashes and configured interpreter profiles.
- `skill.file.open`: materialize one exact file as an issued resource handle.
  Read that handle with `resource.read`.
- `skill.script.run`: execute one exact file using a host interpreter profile.

An active imported method supplies its pinned revision automatically. An explicit
revision cannot override that pin. Historical revisions remain readable only
while their library is still authorized in the caller's namespace/project.
Changing or removing source files after startup cannot change retained bytes.

Configure interpreters and limits in the existing sandbox configuration:

```json
{
  "sandbox": {
    "classes": {
      "skill-script": {
        "timeout_ms": 120000,
        "max_input_resource_bytes": 33554432,
        "max_output_bytes": 65536,
        "network": "none",
        "filesystem": "artifact_write",
        "allow_artifacts": true
      }
    },
    "script_profiles": {
      "python": {
        "program": "python3",
        "arguments": ["-B"],
        "execution_class": "skill-script"
      }
    }
  }
}
```

This extends a configured backend/image/workspace; it does not supply them.
`skill.files` reports configuration, not a successful interpreter readiness probe.
The model supplies a file path, profile ID, literal arguments and optional issued
`resource_refs`. It cannot choose an executable, shell command, environment or
mount. The existing immutable source-snapshot mechanism stages the complete skill
read-only at `/workspace/source`; additional resources appear at `__inputs/0`,
`__inputs/1`, etc. Scripts write deliverables to `/workspace/artifacts`.
Execution disables networking and inherits the selected host class's limits and
artifact policy. Script dependencies must already exist in the configured image.

Normal tool permissions and `operation_reviews["skill.script.run"]` apply.
`deny` blocks execution; `ask` requires a resumable first-party host assignment.
Approval binds the exact interpreter, arguments, source hashes and input resources.
There is no second approval or mounting subsystem. A read-only MCP token cannot
execute scripts. Once execution reaches the sandbox, success, nonzero exit and timeout retain a
`skill-script-execution-receipt.v1` receipt and any bounded output resources.
Validation, policy or workspace failures before execution do not necessarily create
an execution receipt. Collected
artifacts use the existing resource store. Read them with `resource.read`.

## Deployment and verification

The Codex runtime packager includes the matching daemon, administrative CLI and
converter. Repeated `--skills-directory ID=PATH` options validate and configure
external directories. Invalid input stops packaging. The installed
`~/agent/bin/llama-agent-codex-cli` runs that release's CLI without opening the
running daemon's configuration or stores automatically.

Model-free checks cover conversion, package validation, directory revisions,
scoped file access, pinned methods, execution requests and MCP export. Run the
opt-in real backend check with isolated output:

```sh
python3 scripts/test-agent-skill-runtime.py --build build-merge \
  --model-config /path/to/host-model-config.json --output /tmp/skill-runtime-check \
  --model-smoke
```

It requires the configured embedding/model access and a Podman image with Python.
It checks literal arguments, read-only sources, host environment separation,
artifacts, exit code 7 and timeout. `--model-smoke` additionally delegates the
imported method to the configured model and checks actual script-tool use. The
output directory retains configuration, daemon traces, responses and a report;
it must not already exist. Credentials come from the normal external environment.

The technical sandbox path has been exercised end to end. Luna completed one
model-driven run, but later runs exposed inconsistent compact DSL planning;
model-driven execution is not yet demonstrated to be reliable.
