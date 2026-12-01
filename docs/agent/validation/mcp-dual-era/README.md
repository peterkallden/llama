# Protocol compatibility verification

CPU build with `CCACHE_DIR=$HOME/ccache`, 2026-12-01. No model or production process was used.

Built `test-agent-mcp-dual-era`, `llama-agent-mcp-stdio-server-smoke`, and `llama-agent-mcp-http-inbound-dispatcher-smoke`. All three registered CTests passed; see `ctest.txt`.

The new contract test uses isolated real stdio streams and a loopback HTTP server. It checks modern discovery/tool listing without initialization, cache metadata, unsupported versions, Base64 header validation, method mismatches, missing authentication, and unknown methods. Existing smoke fixtures exercise legacy initialization, resource/tool dispatch, authentication and project policy.

A missing direct dependency of the MCP server on `llama-agent-tooling` was exposed by the fake-server link and corrected at the owning target.
