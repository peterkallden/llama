# Local amd64 debug image. SDK/dependency setup is inherited, not repeated at run time.
ARG BASE_IMAGE=localhost/llama-agent-dev:lifecycle-rust-dotnet
FROM ${BASE_IMAGE}
USER root
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends lldb-18 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
ADD https://github.com/Samsung/netcoredbg/releases/download/3.2.0-1092/netcoredbg-linux-amd64.tar.gz /tmp/netcoredbg.tar.gz
RUN python3 -c "from pathlib import Path; import hashlib; assert hashlib.sha256(Path('/tmp/netcoredbg.tar.gz').read_bytes()).hexdigest() == '080eb3b2d2152465f599d3b33d1ee6e747794e11cc0a3773ec689f5e5f2c5afa'" \
    && mkdir -p /opt/llama-agent/debug \
    && tar -xzf /tmp/netcoredbg.tar.gz -C /opt/llama-agent/debug \
    && rm /tmp/netcoredbg.tar.gz
COPY scripts/agent_development_evidence.py scripts/agent-development-lifecycle.py scripts/agent-debug-launch.py /opt/llama-agent/
ENTRYPOINT []
