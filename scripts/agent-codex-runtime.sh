#!/usr/bin/env bash
# Run the existing daemon from a pinned, installed release for Codex.
set -euo pipefail
umask 077
agent_root="${LLAMA_AGENT_ROOT:-${HOME}/agent}"
config="${LLAMA_AGENT_CODEX_RUNTIME_CONFIG:-${agent_root}/config/agent-host-config-codex-runtime.json}"
credentials="${LLAMA_AGENT_CODEX_RUNTIME_ENV:-${agent_root}/config/codex-runtime.env}"
if [[ -r "${credentials}" ]]; then
    set -a
    source "${credentials}"
    set +a
fi
if [[ -n "${LLAMA_AGENT_RUNTIME_CREDENTIALS_FILE:-}" ]]; then
    set -a
    source "${LLAMA_AGENT_RUNTIME_CREDENTIALS_FILE}"
    set +a
fi
server="$(readlink -f -- "${agent_root}/bin/llama-agent-codex-daemon")"
release="$(dirname -- "$(dirname -- "${server}")")"
export LD_LIBRARY_PATH="${release}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export LLAMA_CACHE="${LLAMA_AGENT_CODEX_CACHE:-${HOME}/agent-data/codex-runtime/cache}"
mkdir -p "${LLAMA_CACHE}"
cd "${agent_root}"
exec "${server}" --config "${config}" --agent-trace --generation-trace "$@"
