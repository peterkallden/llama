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
