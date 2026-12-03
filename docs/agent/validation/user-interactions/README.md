# Shared interactions implementation verification

## Host foundation sweep - 2026-12-03

Implemented the shared operation store behind the existing MCP Task facade and
extracted dispatcher assignment ownership from the MCP-specific adapter.
Storage schema, MCP projections and legacy fingerprints are retained. The generic
fingerprint function accepts an explicit method/domain; the MCP facade preserves
its historical `tools/call` domain.

Built with the existing CPU/Cozo/ccache configuration. Five selected CTests
passed with no skips: interaction, shared assignment owner, MCP Tasks, MCP
interaction transport and daemon MCP configuration. See `host-ctest.txt`.
The new assignment test checks single admission/resume, wrong-project/catalog
rejection, write-authority narrowing, original command ceilings, compute-time
preservation, unchanged continuation budgets and idempotent cancellation.

An initial new test exposed both a mistaken assertion and a ceiling check using
`optional<bool>` presence instead of value. Both were corrected; the retained
successful tests check explicit false against a caller whose write ceiling is
true. No policy relaxation was used to pass the tests.

This sweep does not verify native model question generation, pre-plan input,
policy approval, browser interaction or model behavior. Those remain planned.
No production restart, package installation, global SDK changes or push.
