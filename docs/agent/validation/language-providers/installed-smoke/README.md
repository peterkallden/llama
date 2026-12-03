# Rust and C# installed MCP verification

Both controlled two-file projects passed semantic symbols, references and known cross-file callers over HTTP using the current local host build. Each contract read returned one assertion, one validation guard and matching syntax/source hashes. The installed MCP release passed stdio contract reads for the same Cozo-backed source profiles. Contract reads passed again after isolated daemon restart. No model inference; no production registration/configuration changes. Final fixture process exit: 0. See language-summary.json and the raw per-language reports.

The first attempt could not write the default cache from the restricted test process; the rerun used a private cache. A temporary harness symlink initially broke the release runner path; an explicit forwarding wrapper corrected the harness. Neither required production code changes.
