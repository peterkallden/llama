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

## Implementation boundaries

The Python converter owns external frontmatter parsing and deterministic conversion.
The C++ package boundary parses typed `common_agent_skill_bundle` and
`common_agent_skill_file` values and validates immutable file content through the
skill package validator. Unknown bundle/file fields and original JSON key order
survive serialization, preserving existing canonical package fingerprints.
Metadata remains an extensible JSON object; it does not grant tool permissions.

Template libraries own revision identity and caller scope. Both MCP export and
native file tools consume the same typed bundles from verified package data.
The script adapter resolves the pinned method and host interpreter profile, then
uses the invocation snapshot component to prepare or reuse immutable inputs.
That component writes the existing `code-source-snapshot.v1` representation; it
adds no independent resource store, mount implementation or approval system.

The shared sandbox helper retains receipts, logs and artifacts. An execution
evidence description selects their existing schema names and provenance for
skill scripts or development operations. This is presentation metadata, not a
policy grant. Execution authorization remains in the existing tool, review and
sandbox policies.

## Refactoring validation (2026-12-31)

The typed-bundle and evidence refactor passed ten model-free/library/sandbox tests,
the separate Podman backend regression, and the isolated real skill runtime test.
The runtime test exercised read-only sources, literal arguments, authorized inputs,
artifact reads, exit code 7, timeout, read-only token rejection and project isolation.
Receipt schemas, statuses, exit codes and retained output/artifact names matched
the pre-refactor run. A `mcp-builder` export from the previous installed CLI and
the refactored CLI was byte-identical. An isolated copy of pre-refactor Cozo data
and library receipts reopened successfully and published the same method URI.

The separate Luna run invoked `skill.script.run` and `resource.read`, but read
stdout instead of the requested JSON artifact. Its recovery then failed reflection
DSL validation on unsupported `guidance:` / `issues` lines. That model-driven run
failed; it is not counted among the successful technical integration checks.

## Excluding skills

Each skill-directory entry supports an optional `exclude` array of exact skill
names, for example:

```json
{
  "skills": {
    "directories": [
      {"id": "external", "path": "./external-skills", "exclude": ["claude-api"]}
    ]
  }
}
```

Names use the same lowercase/hyphen syntax as skill names; duplicates and glob
patterns are rejected. Unmatched names are ignored, allowing the same setting to
survive external repository updates. Filtering happens before reading skill files
or validating frontmatter. An explicitly excluded single-skill directory can
produce an empty library. A missing or unreadable source directory still fails.

Restart the daemon to apply changes. Excluded methods disappear from discovery,
and their previously pinned library definitions cannot be selected or resumed or
used through skill file/script tools. Historical receipts remain stored for audit;
exclusion does not erase previously issued resources.

The administrative CLI accepts repeated `--agent-skills-exclude NAME` after the
source path. The Python converter accepts repeated `--exclude NAME`. Deployment
packaging accepts repeated `--skills-exclude ID=NAME`, where ID matches an explicit
`--skills-directory ID=PATH`; it writes the exclusions into the installed config.

## Source-backed descriptive blueprints

Directory imports in the daemon use the ordinary configured generation model to
turn the authored instructions into descriptive blueprint steps. The converter
retains all original instructions, using the authored description when the body
is empty; it no longer inserts a generic follow-the-procedure objective. Offline
CLI conversion remains deterministic and uses authored text as its source wrapper.
It does not perform inference.

The host prepares its existing model-residency service before importing methods.
Description generation lazily opens a standard inference session for the selected
profile; local models use the same fitting/session implementation and HTTP models
use the existing HTTP provider. No second transport, model service or cache store
is introduced. No imported script is executed during description generation.

The result contains a goal and one to 32 descriptive steps. Each step has a title,
objective, dependencies on earlier steps and an exact nonempty supporting quote
from the source. The host checks these fields, source quotes, dependencies and the
ordinary package contract. Whitespace-only reflow in a model quote is mapped
back to its exact original source span before retention; words, punctuation and
Markdown must still match. It allows one corrective generation after a failed
attempt. Quotes provide inspectable provenance, not proof that the model has
interpreted every condition correctly. The generated steps do not contain tool
calls and do not grant permissions or create an executable workflow graph.

A private `skill-description.v1` resource records the source digest, requested
model-configuration key, generated descriptions, quotes and validated package.
The generation protocol and source/model identity determine cache lookup; the
accepted descriptions determine the prepared package version. Unchanged imports
reuse that immutable result without loading a generation session. Source or model
configuration changes produce a separate version. Remote weights changing behind
an unchanged model ID cannot be detected by this configuration-based key.

Instruction input and selected-method guidance have a 128 KiB administrative
bound; each generation has a 4096-token output limit. The configured backend's
actual context limits still apply. Unsupported or incomplete generation fails the
import explicitly; it does not silently activate a generic fallback. A missing
SKILL.md or invalid unexcluded metadata remains a source-validation error.

At execution time, the selected method's original procedure text is attached in
reference order as method guidance for planning, drafting and reflection/replanning.
The original user prompt remains separate for objective construction. Host input
continuations retain the prepared prompt instead of appending guidance again.
Tool permissions, version pins and source exclusions continue to apply.

### Validation and restart checks

`scripts/test-agent-skill-runtime.py` exercises an isolated imported skill using
the configured model profile and ordinary daemon. Pass `--reuse-output` with the
same isolated `--output` directory to preserve its stores and verify restart reuse.
This mode checks that the saved description is reused without fresh generation;
it refuses directories whose fixture configuration points at unrelated stores.

Validation on 2026-12-31 passed all nine affected C++/converter test programs and
the isolated native skill integration, including restart reuse. Real Luna
inference generated separate inspect, execute and read/report steps from the
three authored instructions. Original instructions also appeared in the planning
trace. The delegated model task did not complete: its planner exhausted bounded
regeneration on invalid compact DSL syntax before tool execution. Description
generation, restart reuse and native integration therefore passed; complete
model-driven task execution is not established by this run.

## Implementation responsibilities

The daemon template-library facade prepares source packages and publishes verified
snapshots. Its receipt component owns fingerprints, canonical receipt-package
decoding and verification against installed definitions. Read-only discovery
shares these checks but never installs or restores definitions.

Import description inference is owned by a dedicated daemon component. It reuses
the ordinary runtime session and model residency, opens a session only when
generation is requested, and closes it before releasing the model lease.

Refactor validation on 2027-01-01: daemon and CLI builds and eight focused test
programs passed. The isolated Podman fixture passed native execution, retained
exit-code/timeout evidence, authority checks and restart reuse of the same skill
revision. Luna generated the source-backed description, but its delegated plan
was rejected before execution: resource handle normalization required a string
after the plan had represented the indexed result reference as a binding object.
Complete model-driven execution is therefore not a passing acceptance result.
