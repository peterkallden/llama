# Shared language analysis - 2026-12-03

## Scope

Generalize the existing code-analysis path behind the same MCP and native code tools. The implementation uses one LSP transport/session/provider with source-compatible clangd headers, scoped project analysis profiles and host-owned executable settings. No additional workflow engine, graph, memory database or model inference is involved.

The optional syntax adapter uses system Tree-sitter 0.25.9 and content-pinned C++ (v0.23.4), Rust (v0.24.0) and C# (v0.23.1) grammars. Syntax observations are independent from semantic call/reference observations and never establish behavioral invariants.

## Verification setup

Build: `build-agent-cpu-luna`, CPU/Cozo, ccache enabled, `LLAMA_AGENT_CODE_SYNTAX=ON`. Additional language tools are isolated under this ignored build directory: Rust stable 1.100.1 with rust-analyzer/rust-src and csharp-ls 0.28.0 on .NET SDK 10.0.115. They do not replace global user toolchains.

Verification covers:

- Existing C/C++ framing, timeout, watcher, location and real cross-file/overload tests.
- Generic fake Rust/C# servers, advertised capabilities, unsupported call hierarchy, UTF-16 rejection, configuration/workspace requests and rejected server edits.
- Function-scoped syntax assertions and early-exit candidates in C++, Rust and C#.
- Source/profile compatibility and project isolation.
- Real Rust/C# cross-file references, symbols, supported/unsupported call hierarchy and syntax collection.
- Existing adapter, catalog, project-authority and MCP transport checks.
- Optional language extension of the existing project-source HTTP/stdio/Cozo-restart smoke.

Final focused suite: **13 passed, zero failed, zero skipped**. The strengthened same-line overload regression was rebuilt and passed separately afterward. No production code changed after the full successful run. A separate compilation without the syntax feature macro or Tree-sitter linkage passed and returned explicit unavailability. See `ctest.txt`, `overload-ctest.txt`, `syntax-disabled.txt` and `results.json`.

## Limits

Language servers can invoke their project-loading toolchains; source authorization is not process sandboxing. Rust build scripts/procedural macros/check-on-save are disabled in configured profiles. Additional C# analyzers and metadata URIs are disabled. The host rejects server-requested workspace edits and restricts projected file locations to the authorized repository.

Index coverage remains unknown. Unsupported capabilities, not-started sessions, unavailable providers and successful empty result sets are distinct observations. No project-wide coverage or dynamic-call completeness is claimed.

Syntax parsing is bounded and may report errors, missing functions, ABI incompatibility or budget limits. The syntax source hash must match the collected repository source before its candidates replace lexical observations. This check is not an atomic repository snapshot. Build/test profiles and compiler-log parsers remain separate concerns; this change does not claim complete native Cargo/.NET failure parsing.

## C# integration correction

The first real C# smoke initialized the server but found no cross-file references. Inspection of csharp-ls 0.28.0's solution loader showed that `--solution` calls the solution-loading path; passing a `.csproj` there was incorrect. The adapter now materializes a deterministic single-project solution in the existing private source-index cache. It selects only the approved project and does not edit the source tree. The corrected native smoke passes for both Rust and C#.

## Watcher and fixture corrections

The first expanded run exposed a lifetime bug in the new smoke assertion: it iterated a JSON subobject of a temporary parsed value. The raw LSP result contained the correct cross-file caller. The test now retains the parsed result and verifies the actual caller path. External-server fixtures catch exceptions so failed tests unwind and stop their child processes cleanly.

One C++ smoke observed a stopped reader. It did not recur in 62 subsequent serial real-server runs; this alone does not establish its cause. A separate polling/cache-churn diagnostic did reproduce seven unnecessary source-reconciliation events without any changed source file. The scanner treated vanished unselected temporary entries as incomplete source trees. It now tolerates ENOENT only for unselected entries with no known source descendants. Selected paths, known subtrees, permission errors and real watcher overflow retain conservative reconciliation. The same diagnostic reports zero events after the correction, and the existing watcher suite includes a cache-churn regression.

The first language transport fixture used the general `analysis` tool profile for `code.contracts`, which that profile deliberately does not expose. The fixture now uses the existing `code-analysis` profile; production authorization was not expanded. Tool profiles govern exposed operations; project analysis profiles select the approved source/server configuration.

## Final transport result

The extended existing project-source smoke passed with both language servers. It verified HTTP references and contract evidence, read the same approved language profiles through a separate stdio process, restarted the Cozo-backed daemon and repeated language contract reads. Source IDs and source hashes match across all three views. Both languages returned one assertion and one validation guard in the controlled fixtures. The existing source approval, origin checks, revocation, project/resource isolation, graph persistence and compact DSL checks also passed.

Native real-server tests verify the actual known cross-file caller, not only an advertised capability or a successful empty call response. Rust and C# both returned supported call hierarchies. Existing real clangd overload/reference and persistent-index checks passed. This is model-free interface and collection verification, not evidence of complete project-wide analysis or behavioral invariant proofs.

## Integration files

- `tools/agent/code/agent-lsp-protocol.*`, `agent-lsp-session.*`, `agent-lsp-projection.*`: shared protocol, lifecycle and normalized bounded observations.
- `tools/agent/code/agent-lsp-provider.*`: the existing code-provider facade, shared across host entry points.
- `tools/agent/code/agent-clangd-database.*`: clangd database validation and cache publication.
- `tools/agent/code/agent-csharp-project.h`: approved single-project solution adaptation in private host cache.
- `tools/agent/code/agent-code-syntax.*`: optional bounded syntax observations with UTF-16 scope selection and explicit ambiguity.
- `tools/agent/host/agent-project-source-bindings.cpp`: authorized scope/profile binding and provider pooling.
- `common/agent/tooling/adapters/families/code-adapters.cpp`: existing tool projection, source-hash agreement and categorized candidates.

No new MCP tool family, workflow, compiler-log parser, knowledge store or automatic learning/promotion route was introduced. The installed Codex connector was inspected during edits and reported required reconciliation; current-code proof comes from the isolated rebuilt processes, not the previously installed connector.

## Repeat the isolated transport check

The prepared local tool installations can be reused without changing global SDK versions:

```sh
export RUSTUP_HOME="$PWD/build-agent-cpu-luna/language-tools/rustup"
export CARGO_HOME="$PWD/build-agent-cpu-luna/language-tools/cargo"
export RUSTUP_TOOLCHAIN=stable
export DOTNET_CLI_HOME="$PWD/build-agent-cpu-luna/language-tools/dotnet-home"
python3 -B scripts/agent-project-sources-smoke.py build-agent-cpu-luna \
    --rust-analyzer "$RUSTUP_HOME/toolchains/stable-x86_64-unknown-linux-gnu/bin/rust-analyzer" \
    --csharp-ls "$PWD/build-agent-cpu-luna/language-tools/csharp/csharp-ls" \
    --output "$PWD/build-agent-cpu-luna/language-project-sources-smoke"
```

This starts isolated fixture services and uses their own Cozo stores. For normal use, install the language servers on PATH or set the corresponding host executable settings to their absolute paths. Project source profiles reference approved manifests/solutions, not executable paths.

## Installed connector follow-up - 2026-12-03

The restarted connector exposed the updated tools and returned semantic C++ references. Its registry contained only the existing clangd source profile; Rust/C# support does not automatically register project manifests. Background C++ index coverage remained unknown.

A real `code.contracts` request for `agent_lsp_message_decoder::feed` terminated the installed server with SIGSEGV. An isolated copy reproduced the crash, and GDB located it in `text_of` calling `ts_node_end_byte` on a null Tree-sitter name node. Qualified C++ method declarators and anonymous functions can lack the previously assumed name field. Syntax collection now guards absent nodes and resolves qualified method names through their name field. A regression covers a qualified method, an anonymous lambda and an absent symbol.

After correction, all four focused CTests passed: protocol, real Rust, real C# and real clangd references. Separate Rust/C# runs using the installed SDK/server paths found known cross-file references and callers and returned available syntax. The formerly crashing contract request passed through an isolated MCP process with matching source hashes. These are bounded fixture checks, not project-wide coverage claims. The current Codex transport closed during the original crash and requires a restart to load the corrected package.

## Independent simple-project verification after connector restart

The two-file Rust and C# fixtures passed semantic symbols, references and known cross-file callers through the current HTTP host build. Each returned one symbol, two references, one caller edge, one assertion and one validation guard. Source hashes matched. The installed MCP release `language-providers-8bed1e68dd-20261203` passed stdio contract reads using the same approved Cozo-backed language profiles; the reads also passed after isolated daemon restart. The extended fixture script now retains its explicit symbol/caller checks.

See [installed-smoke/README.md](installed-smoke/README.md) and [installed-smoke/language-summary.json](installed-smoke/language-summary.json). The run exited successfully without model inference or production registry/configuration changes. Raw local evidence remains under `build-agent-cpu-luna/restarted-language-mcp-check/results`. These fixture results do not establish completeness for larger projects.
