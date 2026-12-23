# Contract structure, ownership and naming

Contract definitions belong to the domain or boundary that owns their meaning. Storage and transport code reuse these definitions instead of maintaining separate field lists.

## Naming rules

- Use singular `*-contract.{h,cpp}` for one coherent contract family, even when it contains several related C++ types.
- Use plural directory names such as `contracts/` for collections of contract families. Collection headers such as `agent-events.h` and test suites that test multiple contracts retain meaningful plurals.
- Use `*-json.{h,cpp}` for typed JSON mappings and codecs, `*-schema` for schema construction, and `*-validator` for validation machinery.
- Contract-library targets use plural `*-contracts` when they bundle several contract definitions. `llama-agent-domain-contracts` contains dataset and investigation contracts; its former dataset-only name did not describe its actual contents. No new library was created just to mirror a directory.
- Keep C++ symbol names, JSON fields, schema IDs and stored formats stable during a file/target rename. Do not retain obsolete include-path aliases or a second implementation.

## Current ownership

| Responsibility | Location | Build owner |
|---|---|---|
| Generic JSON-schema validation | `common/json-schema-validator.{h,cpp}` | `llama-json-schema-validator`, enabled with the agent runtime |
| Typed JSON field visitors and primitive codecs | `common/json-field-mapping.h` | Header-only common mechanics |
| Dataset identity, descriptors, columns, JSON mappings and invariants | `common/agent/dataset/dataset-contract.{h,cpp}`, `dataset-json.{h,cpp}` | `llama-agent-domain-contracts` |
| Investigation facts and invariants | `common/agent/investigation/investigation-contract.{h,cpp}` | `llama-agent-domain-contracts` |
| Investigation context, access, source and prioritization helpers | `common/agent/investigation/` | Existing runtime/tooling owners; no new library split |
| Shared workspace identity and manager | `common/agent/workspace/` | Existing agent owners |
| Agent request, result, inbound request, events, failures, learning and recovery | `common/agent/contracts/` | Existing agent runtime boundary |
| Runtime JSON, JSONL, SSE and response framing | `common/agent/protocol/` | Existing runtime/protocol owners |
| Resource domain and public JSON projection | `common/resource/resource-contract.h`, `resource-json.h` | Resource/common boundary |
| Full plan domain contracts | `common/plan/plan-contract.{h,cpp}` | Plan package |
| Resource and web operation results | `common/agent/tooling/contracts/resource-tool-contract.{h,cpp}`, `web-tool-contract.{h,cpp}` | `llama-agent-tooling` |
| Combined tool result API and remaining memory/plan summaries | `common/agent/tooling/contracts/tool-result-contract.{h,cpp}` | `llama-agent-tooling` |
| Tool registration, model projections and execution adapters | `common/agent/tooling/catalog/`, `schema/`, `adapters/` | `llama-agent-tooling` |
| Host daemon and MCP framing | `tools/agent/daemon/`, `tools/agent/mcp/` | Existing host/transport packages |

`agent/agent-contract.h` remains the public agent umbrella. It includes the narrow runtime contract headers. `agent/data-store.h` stays shared because its interface spans datasets, investigation facts and research storage; moving it into the dataset directory would misstate ownership.

## Directory outline

```text
common/
  json-field-mapping.h
  json-schema-validator.{h,cpp}
  resource/
    resource-contract.h
    resource-json.h
  plan/
    plan-contract.{h,cpp}
  agent/
    agent-contract.h
    contracts/
      agent-request.h
      agent-result.h
      agent-inbound-contract.h
      agent-events.h
      agent-failures.h
      agent-learning.h
      agent-recovery.h
    dataset/
      dataset-contract.{h,cpp}
      dataset-json.{h,cpp}
    investigation/
      investigation-contract.{h,cpp}
      investigation-context.{h,cpp}
      investigation-access.h
      investigation-sources.h
      investigation-log-parser.h
      investigation-prioritization.cpp
    workspace/
      workspace-contract.h
      workspace-manager.h
    protocol/
      runtime-json-contract.{h,cpp}
      agent-jsonl.{h,cpp}
      agent-sse.{h,cpp}
      agent-response.{h,cpp}
    tooling/contracts/
      resource-tool-contract.{h,cpp}
      web-tool-contract.{h,cpp}
      tool-result-contract.{h,cpp}
      tool-result-schema.h
      tool-runtime-contract.h
      project-source-contract.h
```

The naming sweep also makes the inference, host runtime, selection, tool-result JSON, FlyDelta and oracle contract filenames singular. Their implementation ownership remains unchanged.

## Shared typed mappings

Dataset references, columns and descriptors each have one typed field list used for encoding, decoding and structural schema generation. Cozo and SQLite call the same descriptor codec. The native/MCP success envelope composes dataset references from that domain mapping. SQLite preserves capabilities and read context across reopen/list operations.

Resource public descriptor, metadata and lineage projections are explicit in the resource domain. Tooling owns read/inspect results and paging ranges. Web-fetch full/preview results share HTTP field mappings; one preview-limit constant supplies the default preview budget and its schema annotation.

Resource operations advertise generated host result schemas while retaining their previous generic native model projections. Web fetch generates host and model result schemas from the same preview mapping. A frozen pre-migration schema snapshot checks model-schema equality. The native bridge is tested separately from host schema composition.

Optional lineage, encoding, next-page offset and retained-body references keep their omission rules. Zero counters and false flags remain present. Resource paging calculations and UTF-8 boundaries remain unchanged. Public resource descriptors do not gain private storage identities or request provenance. Compact dataset references do not gain host read contexts or full provenance.

The generic schema validator has one compilation unit and one owning library. MCP server and smoke consumers link that library instead of compiling their own copies. The agent runtime installation closure explicitly includes the validator and the renamed domain-contract library.

## Compatibility boundaries

These mappings do not replace all builtin tool schemas. Web-search provider payloads remain opaque. Existing domain validators still own URI validity, row/column consistency, descriptor limits, import provenance and virtual-source prerequisites. Dataset-dependent column membership belongs in the authorized invocation path, not in a string type.

Historical missing dataset fields retain C++ defaults. A missing Cozo URI still falls back to its metadata key at the Cozo boundary. Existing unknown column/header enum fallback policy remains; unsupported storage/count enums fail. Malformed field types fail without replacing the caller's prior object.

The naming sweep changes source include paths and two library filenames. Source consumers and packaged binaries must be rebuilt together. C++ symbols, serialized keys, schema IDs, model weights, ALC admission rules, resource persistence formats, legacy plan-store projections and artifact fingerprint material are not renamed or migrated.

## Follow-up candidates

- Typed memory and plan-get summaries in tooling, separate from full persisted plan state.
- Resource-store persistence codecs, after comparing storage-only fields and historical defaults. Do not substitute the public projection for a persistence codec.
- Full plan persistence and artifact fingerprints, using locked historical records and digest checks before changing their representation.

## Naming-sweep verification

- 35 C++ source/header files moved; normalized moved-file bodies are unchanged apart from includes.
- Qualified old source references and missing renamed direct includes in the generated compilation database: zero.
- Validator compilation units: one, shared by MCP and smoke consumers through linking.
- Daemon, CLI, MCP server and affected model-free consumers build successfully.
- 20 selected CTests pass, including stdio/HTTP MCP coverage; the separate local MCP agent-tools check and SQLite integration also pass.
- SQLite links the renamed domain library. Daemon, CLI and MCP server dependencies contain both new library names and neither old name, with no missing libraries.
- Generated installation metadata includes the renamed libraries. No release package installation or deployment was performed.
- A separate configuration with agent runtime disabled passes. The existing analysis profile was regenerated without building that alternate configuration; the moved validator is present in its compilation database. Whole-project semantic index coverage remains unknown.

The HTTP MCP smoke previously used a handwritten resource fixture with a string where the real producer returns an object. Its representative resource samples now use the production typed serializers; a negative regression check retains rejection of the invalid string shape. Validation was not weakened.
