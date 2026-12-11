# Extend a local agent development image; build-time downloads never enable
# network access for project execution. Build from the repository root.
ARG BASE_IMAGE=localhost/llama-agent-dev:lifecycle-local
FROM ${BASE_IMAGE}
USER root
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        cargo rustc dotnet-sdk-8.0 \
    && rm -rf /var/lib/apt/lists/*
ENV HOME=/tmp/lifecycle-home \
    CARGO_HOME=/tmp/lifecycle-cargo \
    DOTNET_CLI_HOME=/tmp/lifecycle-home \
    DOTNET_CLI_TELEMETRY_OPTOUT=1 \
    DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1 \
    DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE=true \
    NUGET_PACKAGES=/opt/llama-agent/nuget/packages
# .NET native named mutexes resolve the passwd home, not just HOME.
RUN python3 -c "from pathlib import Path; p=Path('/etc/passwd'); rows=[x.split(':') for x in p.read_text().splitlines()]; assert sum(x[0]=='root' for x in rows)==1; [x.__setitem__(5,'/tmp/lifecycle-home') for x in rows if x[0]=='root']; p.write_text('\n'.join(':'.join(x) for x in rows)+'\n')"
COPY scripts/agent_development_evidence.py scripts/agent-development-lifecycle.py /opt/llama-agent/
RUN dotnet new mstest --framework net8.0 --no-restore --output /tmp/cache-tests \
    && dotnet restore /tmp/cache-tests/cache-tests.csproj \
    && mkdir -p /opt/llama-agent/lifecycle-examples \
    && cp /tmp/cache-tests/cache-tests.csproj /opt/llama-agent/lifecycle-examples/Cached.Tests.csproj \
    && rustc --version && cargo --version && dotnet --version \
    && rm -rf /tmp/cache-tests /tmp/lifecycle-home
ENTRYPOINT []
