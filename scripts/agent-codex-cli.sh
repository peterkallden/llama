#!/usr/bin/env bash
# Use the CLI and converter from the same installed release as the Codex daemon.
set -euo pipefail
agent_root="${LLAMA_AGENT_ROOT:-${HOME}/agent}"
release="$(readlink -f -- "${agent_root}/codex-runtime-current")"
export LD_LIBRARY_PATH="${release}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export LLAMA_AGENT_SKILLS_CONVERTER="${release}/share/llama-agent/agent-skills-convert.py"
exec "${release}/bin/llama-agent" "$@"
