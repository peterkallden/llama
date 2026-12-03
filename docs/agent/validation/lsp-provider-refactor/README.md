# LSP provider responsibility refactor - 2026-12-03

## Scope

One host construction/configuration seam and one tool-binding seam now serve CLI, daemon, stdio and registered project profiles. Server-specific project preparation, watched inputs, metadata publication and bounded index seeding live in `agent-lsp-project.*`. Query ordering/reconciliation stay in the shared provider; subprocess ownership stays in the LSP session. Existing scope checks, source identities, legacy configuration and clangd compatibility facades remain. Generic scope provenance now names the actual language server.

## Verification

CPU/Cozo build with ccache and syntax support enabled. Rebuilt affected providers, native tests, daemon, stdio server, web and legacy transport fixtures. All **11 distinct selected CTests passed after the documented retries**. This was not a single uninterrupted 11/11 suite:

- Initial code suite: 8/9 passed; C# hit its existing semantic timeout while a large build was running. A separate retry passed in about 15 seconds without code changes. The timing alone does not establish a root cause.
- Initial legacy suite: stdio passed; daemon failed because the default source-index cache could not be protected from the restricted test process. The daemon test passed with a separate writable `LLAMA_CACHE` under the build directory.
- Both new construction/binding tests passed. The no-Clang companion compiles the actual host implementation without the Clang feature macro and links the shared LSP library without the runtime host. Rust/C# remain selectable while the legacy clangd gate is disabled. This is not a full second product build with all Clang options disabled.
- Real Rust/C# fixtures found cross-file references and callers and verified actual-server provenance for symbols and enclosing caller scopes.
- The extended project-source smoke passed HTTP, stdio and Cozo restart reads for both languages. It checked actual-server function-scope provenance, matching syntax/source hashes, project isolation, revocation and existing compact evidence behavior. The final process exited with code 0.

The project's own `code.references` also located the shared legacy factory's CLI, daemon and stdio call sites after background indexing; index coverage remains unknown. Source search supplemented that result.

No model inference, production restart, installed-release replacement, source-registry migration or global SDK change was performed. Raw local transport evidence remains in `build-agent-cpu-luna/lsp-refactor-smoke/results`; committed summaries and all selected CTest outcomes are alongside this report.

## Limits

The tests cover controlled projects and host contracts, not complete project-wide references, dynamic execution or general language-server compatibility. Existing server limitations and conservative index coverage reporting remain. Compiler-log parsers and native build/test execution profiles are separate from semantic code analysis.
