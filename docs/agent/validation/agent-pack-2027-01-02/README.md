# Agent test package corrections, 2027-01-02

The initial `llama-agent-build-pack` build succeeded, but the subsequent
`ctest --test-dir build-merge -L agent --output-on-failure` run reported eight
failures or missing executables out of 334 registrations. Eighteen tests skipped.

## Findings and corrections

- Flat DSL string fallback accepted `=>` for an operator constrained by an enum.
  Check parsed literal values against the field's enum, including quoted values.
  Preserve deferred references and optional null omission. Regression coverage
  includes accepted bare/quoted members and rejected punctuation, text and numbers.
- An empty model-completed workflow argument seed returned an empty output string.
  Preserve its normalized `{}` while still requesting model argument completion.
  The existing route compiler test also contained obsolete Eurostat revisions.
  Its expected revisions now match the shipped workflow definitions.
- Grounded drafts receive host-rendered evidence before final review. The FlyDelta
  fixture incorrectly expected the raw draft to be returned unchanged. The fixture
  now checks the rendered response. Learning-source matching also recognizes that
  exact rendered response while retaining claim, evidence and final-check gates.
- Three SQLite smoke targets were registered with CTest but absent from build-pack
  dependencies. Include them when available so a clean package build produces them.
- The .NET lifecycle fixture wrote first-use files to the user's read-only profile.
  Give this disposable fixture its own `DOTNET_CLI_HOME` before invoking .NET.
- The daemon MCP configuration fixture used the user's source-index cache. Give
  the fixture its own `LLAMA_CACHE` under its temporary configuration directory.
  Production cache permission and ownership checks remain in force.

## Verification

The rebuilt package passed all nine focused tests, including the eight prior
failures and the expanded tool-output codec regression tests. The full agent CTest
rerun completed in 275.38 seconds with 316 passed, 18 skipped and zero failures
across 334 registrations. Optional model and platform tests retain their normal
skip conditions. This validation does not establish real-model task performance.
