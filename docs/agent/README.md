# llama-agent

[![Agent verification (Linux)](https://github.com/peterkallden/llama/actions/workflows/agent-ci.yml/badge.svg?branch=feature%2Fllama-agent)](https://github.com/peterkallden/llama/actions/workflows/agent-ci.yml)
[![Agent verification (Android)](https://github.com/peterkallden/llama/actions/workflows/agent-ci-android.yml/badge.svg?branch=feature%2Fllama-agent)](https://github.com/peterkallden/llama/actions/workflows/agent-ci-android.yml)
[![Agent verification (sanitizers)](https://github.com/peterkallden/llama/actions/workflows/agent-analysis.yml/badge.svg?branch=feature%2Fllama-agent)](https://github.com/peterkallden/llama/actions/workflows/agent-analysis.yml)
[![Agent development package (.tar.gz)](https://github.com/peterkallden/llama/actions/workflows/agent-package-archive.yml/badge.svg)](https://github.com/peterkallden/llama/actions/workflows/agent-package-archive.yml)
[![Agent development package (Debian/Ubuntu)](https://github.com/peterkallden/llama/actions/workflows/agent-package-debian.yml/badge.svg)](https://github.com/peterkallden/llama/actions/workflows/agent-package-debian.yml)
[![Agent development package (Windows)](https://github.com/peterkallden/llama/actions/workflows/agent-package-windows.yml/badge.svg)](https://github.com/peterkallden/llama/actions/workflows/agent-package-windows.yml)
[![Agent container images](https://github.com/peterkallden/llama/actions/workflows/agent-container-images.yml/badge.svg)](https://github.com/peterkallden/llama/actions/workflows/agent-container-images.yml)
[![Latest agent tag](https://img.shields.io/github/v/tag/peterkallden/llama?filter=llama-agent-v*&sort=semver)](https://github.com/peterkallden/llama/tags)

`llama-agent` is a resident agent runtime built on llama.cpp. It provides
host-controlled tools and capabilities, persistent memory and planning,
bounded reflection and research, resource handling, daemon operation, and MCP
integration.

## Current workflow state

The agent workflows provide separate signals for build confidence and
distribution readiness:

| Workflow | State it represents |
| --- | --- |
| [Agent verification (Linux)](../../.github/workflows/agent-ci.yml) | Linux agent contracts, Cozo integration, and Kubernetes sandbox verification |
| [Agent verification (Android)](../../.github/workflows/agent-ci-android.yml) | Android development app and arm64 native build; runs in parallel with Linux Agent CI |
| [Agent verification (sanitizers)](../../.github/workflows/agent-analysis.yml) | Linux AddressSanitizer and UndefinedBehaviorSanitizer checks |
| [Agent development package (.tar.gz)](../../.github/workflows/agent-package-archive.yml) | Verified development archive from the Linux staging package |
| [Agent development package (Debian/Ubuntu)](../../.github/workflows/agent-package-debian.yml) | Native Ubuntu/Debian package after the verified development archive |
| [Agent development package (Windows)](../../.github/workflows/agent-package-windows.yml) | Windows CPU dev ZIP/MSI after Windows package tests and staging validation |
| [Agent release packages](../../.github/workflows/agent-release.yml) | Versioned Linux CPU/CUDA/Vulkan tar.gz and Debian packages plus Windows CPU/CUDA/Vulkan ZIP/MSI from `llama-agent-v*` tags |
| [Agent container images](../../.github/workflows/agent-container-images.yml) | Development image from the `.tar.gz` package and backend images from releases |

Workflow badges show the latest workflow result for the selected ref. The
evidence-based milestone record is maintained in
[Agent Assurance](agent-assurance.md).

Runtime blueprints, workflow contracts, route compilation and domain-adapter
boundaries are documented in [Agent Workflows](agent-workflows.md); these are
separate from the CI workflows listed above.

Shared domain contracts, typed JSON mappings and package ownership are described
in [Contract Ownership](agent-contract-ownership.md).

Source repository navigation, semantic code operations, their bootstrap
workflows and current graph-presentation limits are documented in
[Source Code Analysis](code-analysis.md).

The Android development workflow currently validates the Android example, the
arm64 native build and an emulator smoke for the native SQLite memory/plan
stores on the agent branch. The SQLite store remains optional; the Android
example uses it as its constrained native storage profile and does not enable
Cozo, daemon or external sandbox backends.

## Workspace capabilities and recent changes

The following is a source-level overview of the recent workspace additions,
reviewed on 2026-10-23. It describes implemented responsibilities, not a claim
that all current paths have passed browser or model verification. Older test
results apply to their recorded commit and environment; later additions need
their own evidence in [Agent Assurance](agent-assurance.md).

| Area | Current implementation | Detailed documentation |
| --- | --- | --- |
| Projects, chats and resources | Project/chat navigation, persisted transcripts, background turns, scoped resource browsing and titles from the latest completed turn's persisted plan goal | [Web client](../../examples/llama-agent.web/README.md) |
| Research across chats | Scope-owned research identity, immutable published revisions, chat-owned drafts and compare-and-swap publication; evidence graphs use explicit saved anchors | [Persistent research and visualization](agent-runtime.md#persistent-research-and-visualization) |
| Document authoring | New, Upload, Open/import, atomic title/body saves, protected draft switching and download of current editor content | [Document editor](document-editor.md) |
| Visualizations and reports | Dataset projections, retained PNG snapshots and figures in saved report views; research and code share the generic relationship renderer | [Visualization and report integration](agent-investigation.md#dataset-visualizations), [report editor](document-editor.md) |
| Mixed-source investigation | Documents, explicitly mapped JSONL/CSV logs and configured search sources in one revisioned case; nine workflow families | [Investigation Workspace](agent-investigation.md) |
| Actors and associations | Anchored mentions, separate actor candidates, proposed links and host-authorized analyst decisions with immutable review history | [Actor review](agent-investigation.md#user-review-of-actor-associations) |
| Source code analysis | `code.inspect`, `code.refresh`, `code.symbols`, `code.references`, `code.calls`, two starter workflows and bounded one-hop call graphs | [Source Code Analysis](code-analysis.md) |
| Remote text inference | Explicit HTTP model-catalog profiles keep daemon tools and state local while sending generation requests to `llama-server` | [HTTP inference profiles](agent-http-inference.md) |

Code call graphs currently describe the host's live repository state; they do
not freeze a commit or provide binary, control-flow or data-flow analysis.
Structured log import requires an explicit supported format and mapping.
Text anchors and analyst association decisions preserve provenance without
establishing factual truth, independent corroboration or causality.

## Distribution

- [Agent releases](https://github.com/peterkallden/llama/releases) contain
  versioned CPU, CUDA, and Vulkan packages published from `llama-agent-v*` tags.
  Each release contains one Debian package for each backend:

  ```text
  llama-agent-cpu_<version>_amd64.deb
  llama-agent-cuda_<version>_amd64.deb
  llama-agent-vulkan_<version>_amd64.deb
  ```

  Windows releases contain matching backend artifacts:

  ```text
  llama-agent-cpu-windows-x64-<version>.zip
  llama-agent-cpu-windows-x64-<version>.msi
  llama-agent-cuda13-windows-x64-<version>.zip
  llama-agent-cuda13-windows-x64-<version>.msi
  llama-agent-vulkan1.4-windows-x64-<version>.zip
  llama-agent-vulkan1.4-windows-x64-<version>.msi
  ```

  Windows artifact names use the short backend labels `cuda13` and `vulkan1.4`;
  the exact toolkit/SDK versions (`13.5` and `1.4.357.0`) are recorded in the
  release manifest.

  The Debian package names are `llama-agent-cpu`, `llama-agent-cuda`, and
  `llama-agent-vulkan`; they conflict with one another so only one backend is
  installed. Release metadata records the agent version, CI build number,
  upstream llama.cpp build, commit, and backend.
- [Development `.tar.gz` packages](https://github.com/peterkallden/llama/actions/workflows/agent-package-archive.yml),
  [Debian development packages](https://github.com/peterkallden/llama/actions/workflows/agent-package-debian.yml),
  and [Windows development packages](https://github.com/peterkallden/llama/actions/workflows/agent-package-windows.yml)
  are dated GitHub Actions artifacts for testing `feature/llama-agent`.
  They are not GitHub Release assets; open a successful workflow run and
  download its artifact. Development archive names have the form
  `llama-agent-dev-<timestamp>-run-<run-id>.tar.gz`.
- [Android development artifacts](https://github.com/peterkallden/llama/actions/workflows/agent-ci-android.yml)
  are published by the Android verification workflow for `feature/llama-agent`.
  A successful run can provide:

  ```text
  llama-agent-dev-android          # Android development app artifact
  llama-agent-dev-android-native   # arm64-v8a native CPU/Vulkan libraries and smoke binaries
  ```

  These are GitHub Actions artifacts for development and testing, not release
  APK/AAB assets. The Android example currently targets arm64-v8a, builds CPU
  with Android NEON and Vulkan support, and uses the SQLite storage profile;
  there is no versioned Android release package in the release workflow yet.
- [Release container images](https://github.com/users/peterkallden/packages?repo_name=peterkallden%2Fllama)
  are published to GitHub Container Registry. Pull a release image with:

  ```bash
  docker pull ghcr.io/peterkallden/llama/llama-agent:cpu-amd64-latest
  docker pull ghcr.io/peterkallden/llama/llama-agent:cuda13-amd64-latest
  docker pull ghcr.io/peterkallden/llama/llama-agent:vulkan1.4-amd64-latest
  ```

  The [development container package](https://github.com/users/peterkallden/packages/container/package/llama%2Fllama-agent-dev)
  is published separately from the verified `.tar.gz` workflow artifact. The
  development workflow currently publishes a CPU image:

  ```bash
  docker pull ghcr.io/peterkallden/llama/llama-agent-dev:cpu-amd64-latest
  ```

  Development CUDA and Vulkan images are not published yet; those backends
  currently belong to the release-image matrix.

  The development image also contains the external tools used by the current
  local processors and diagnostics: C/C++ build tools, Clang/clangd, GDB,
  Pandoc, Python 3, Tesseract, MuPDF (`mutool`) and Ghostscript (`gs`). The
  image build runs a capability smoke that verifies these commands and a
  small C++/Pandoc operation. It deliberately does not install nested
  Docker, Podman, LXC or Kubernetes runtimes.

  The development image uses `sandbox.backend: none` because the container is
  itself the development environment. Trusted local processors remain
  available; tools that require an actual sandbox backend stay unavailable
  until the host supplies Docker/Podman, Kubernetes or LXC outside the image.

  Podman uses the same image names; replace `docker pull` with `podman pull`.

  The release image labels use the short backend labels `cuda13` and
  `vulkan1.4`. The exact build versions are recorded in the image metadata:
  CUDA 13.3 and Vulkan SDK 1.4.357.0. The Linux release workflow currently
  provisions Vulkan SDK 1.4.350.1 for the native Linux Vulkan package.

## Quick start

For scoped search sources, case storage, evidence handling, and the Investigation
Workspace UI, see [Investigation Workspace](agent-investigation.md).

For prerequisites, supported build profiles, environment setup, CMake options,
and CTest labels, see [Agent Build](agent-build.md). A first daemon
configuration can be generated with
[`scripts/agent-config-bootstrap.sh`](../../scripts/agent-config-bootstrap.sh):

```bash
./scripts/agent-config-bootstrap.sh \
  --model models/model.gguf \
  --embedding-model models/embedding.gguf \
  --cozo-root data \
  --output agent-daemon-config.json
```

The daemon and its JSONL control plane are described in
[Agent Daemon Usage](agent-daemon-usage.md). That guide also covers
persistent stores, model mounts, daemon logs, authentication, tool exposure,
remote MCP providers, status/readiness, and Docker usage.

## Runtime areas

- **Runtime orchestration** — sessions, turns, thinking modes, reflection,
  deliberate planning, research, cancellation, deadlines, and bounded async
  execution. See [Agent Runtime](agent-runtime.md) and the cross-cutting
  [runtime seams and ownership](agent-runtime-seams.md) guide. Required-tool
  repair is specified separately in [agent-repair-contract.md](agent-repair-contract.md).
- **Tools and capabilities** — host-owned profiles, local tools, diagnostics,
  repository/workspace operations, data tools, resources, and optional remote
  MCP providers. The OpenAPI provider design and configuration contract are
  documented in [OpenAPI tool provider](agent-openapi-tool-provider.md).
  Modular provider configuration is documented in
  [Agent configuration fragments](agent-config-fragments.md).
- **Memory, plans, and resources** — persistent Cozo-backed stores and a
  resource boundary for turn inputs, generated artifacts, and resource
  references. Temporal memory semantics and history/current retrieval are
  documented in [Agent Memory](agent-memory.md).
- **Model adaptation (in progress)** — a host-supervised path from qualified
  turn evidence to reproducible training corpora, an external QLoRA worker,
  and evaluated LoRA adapters. See
  [Agent model adaptation](agent-model-adaptation.md).
- **Semi-oracle RuleSets (experimental)** — bounded host verification for
  session-scoped placement games and exact one-variable linear algebra, with
  explicit provenance and a bridge into the existing FlyDelta teaching
  relation: [Semi-oracle RuleSets](agent-semi-oracle.md).
- **Tokenwise recirculation PoC (experimental)** - opt-in CPU/Qwen2/Qwen3/Phi3 same-token
  replay and isolated window-refinement tests with frozen weights, independent
  KV replay checks and model-free contracts. Resident server activation and
  FlyDelta policy reuse are not yet connected. Quality benefit remains under
  evaluation. See the
  [PoC contract and commands](../../pocs/agent/recirculation/README.md).
- **Adaptive Latent Computation (experimental)** - opt-in dense-Qwen residual
  observation and offline latent dynamics experiments with frozen model weights.
  See the [research architecture and protocol](../research/alc/README.md).
- **FlyDelta sideband learning (experimental)** — resident-model capture,
  bounded counterfactual search and steering overlays for a frozen model,
  with host verification and lifecycle gates. Historical outcome guidance
  defaults to observational `shadow` mode; experimental guidance can influence
  Whirlpool, Deep and TFO-lite. Implemented runtime paths and model-free
  contracts do not by themselves establish learned behavioral benefit or
  fewer probes. Configuration, trace fields and current verification limits
  are documented in [FlyDelta sideband learning](agent-flydelta.md). The
  read-only `prediction.predict` MCP tool can inspect retrospective predictions
  for host-issued FlyDelta observations; it cannot submit or verify outcomes.
  New development sessions
  should begin with the [FlyDelta session bootstrap](agent-flydelta-session-bootstrap.md),
  which also defines the end-of-sweep documentation gate.
- **Model residency and multi-model scheduling (in progress)** — named
  generation profiles, shared resident model handles, per-session contexts,
  profile pinning, eviction and backend-neutral inference admission. See
  [Agent model residency and multi-model scheduling](agent-model-residency.md).
- **Multimodal runtime** — staged native image/audio support through the
  server-context backend, with host-owned resource resolution and OCR/page-
  image fallback. See [Agent multimodal runtime](agent-multimodal.md).
- **Daemon and protocols** — foreground JSONL administration, TCP and Unix
  transports, inbound MCP, readiness/status reporting, and systemd examples.
  The optional `llama-agent-web` binary is only an HTTP/SSE protocol adapter
  over the daemon's JSONL/TCP boundary; it does not add a second agent host.
  The matching Vue 3/TypeScript example client is in
  [`examples/llama-agent.web`](../../examples/llama-agent.web/README.md).
  It owns presentation and browser transport only; daemon semantics remain
  authoritative. It uses HTTP for commands/uploads and fetch-based SSE for
  runtime events, which also permits bearer authentication in browsers.
- **Sandbox workspaces** — capability-checked Docker/Podman, Kubernetes and
  optional LXC execution with deterministic local/sandbox fallback and
  artifact handling. See [Agent Sandbox Workspaces](agent-sandbox-workspaces.md).

## User questions and operation approval

[Shared user interactions and operation approval](user-interactions.md) describes
host ownership, pause/resume, caller authority, question versus approval semantics,
and the implementation status. The linked implementation plan and verification
record distinguish delivered contracts from pending native tools and UI.

## MCP integration

Inbound legacy and stateless modern protocol support, and read-only Skills derived from existing method libraries, are documented in [MCP protocol generations and method Skills](mcp-skills.md). Asynchronous agent assignments and stdio forwarding are documented in [MCP Tasks](mcp-tasks.md).

The runtime can expose approved agent tools to MCP clients and can connect to
approved external MCP providers. Stdio, HTTP, JSONL, authentication,
delegation, and provider configuration are covered by
[Agent Daemon Usage](agent-daemon-usage.md). The bounded agent-to-agent MCP
design is documented in the
[Remote MCP Scheduler Plan](agent-remote-mcp-scheduler-plan.md).

## Configuration and examples

Copyable configurations and protocol fixtures are available in
[`docs/examples`](../examples):

- [`agent-config.example.json`](../examples/agent-config.example.json)
- [`agent-bootstrap-workflows-v1.json`](../examples/agent-bootstrap-workflows-v1.json)
- [`agent-host-config-sqlite.json`](../examples/agent-host-config-sqlite.json)
- [`agent-host-config-capabilities.json`](../examples/agent-host-config-capabilities.json)
- [`agent-host-config-remote-http.json`](../examples/agent-host-config-remote-http.json)
- [`openapi-tool-provider.json`](../examples/openapi-tool-provider.json)
- [`openapi-sales-contract.json`](../examples/openapi-sales-contract.json)
- [`agent-host-config-stdio.json`](../examples/agent-host-config-stdio.json)
- [`agent-host-config-model-catalog.json`](../examples/agent-host-config-model-catalog.json)
- [`agent-host-config-jsonl-tcp.json`](../examples/agent-host-config-jsonl-tcp.json)
- [`agent-host-config-jsonl-unix.json`](../examples/agent-host-config-jsonl-unix.json)
- [`agent-daemon-requests.jsonl`](../examples/agent-daemon-requests.jsonl)
- [`llama-agent-daemon.service`](../examples/llama-agent-daemon.service)

The packaged Docker image uses persistent mounts for `/models`,
`/etc/llama-agent`, `/var/lib/llama-agent/data`, and `/var/log/llama-agent`.
The entrypoint bootstraps `/etc/llama-agent/config.json` only when it is
missing. Published images are
available through the owner's [Packages](https://github.com/users/peterkallden/packages?repo_name=peterkallden%2Fllama)
page when the corresponding workflows have completed successfully.

### GPU access in release containers

The release images use separate CPU, CUDA and Vulkan builds. Exposing a device
to a container and selecting GPU layers in the agent configuration are both
required. These examples assume a host `models` directory with `model.gguf`
and `embedding.gguf`, and start in daemon mode. Use the actual model paths and
configure the network and persistent data mounts for your deployment.

For NVIDIA CUDA, install a compatible host driver and NVIDIA Container Toolkit.
For Docker, configure the NVIDIA runtime and request the GPU:

```sh
docker run --rm --gpus all \
  -e LLAMA_AGENT_MODE=daemon -e LLAMA_AGENT_GPU_LAYERS=99 \
  -v "$PWD/models:/models:ro" \
  ghcr.io/peterkallden/llama/llama-agent:cuda13-amd64-latest
```

For Podman, configure NVIDIA CDI and request the CDI device:

```sh
podman run --rm --device nvidia.com/gpu=all \
  -e LLAMA_AGENT_MODE=daemon -e LLAMA_AGENT_GPU_LAYERS=99 \
  -v "$PWD/models:/models:ro" \
  ghcr.io/peterkallden/llama/llama-agent:cuda13-amd64-latest
```

For Intel or AMD Vulkan, the Vulkan image includes Mesa Vulkan drivers. Pass
the render device and its numeric group ID; replace `renderD128` with the
host device you intend to use:

```sh
render_device=/dev/dri/renderD128
render_gid=$(stat -c '%g' "$render_device")
podman run --rm --device "$render_device:$render_device" --group-add "$render_gid" \
  -e LLAMA_AGENT_MODE=daemon -e LLAMA_AGENT_GPU_LAYERS=99 \
  -v "$PWD/models:/models:ro" \
  ghcr.io/peterkallden/llama/llama-agent:vulkan1.4-amd64-latest
```

The same device and group options can be used with Docker. Rootless device and
supplementary-group handling depends on the host's container configuration;
verify that the `llama-agent` user in the container can open the render node.
NVIDIA Vulkan requires a compatible NVIDIA Vulkan ICD and driver libraries in
the container in addition to device access; the Mesa installation is for
Intel/AMD and does not establish NVIDIA Vulkan support.

The release entrypoint applies `LLAMA_AGENT_GPU_LAYERS` only while creating a
missing configuration. With a persisted or explicitly mounted configuration,
set `runtime.n_gpu_layers` in that file instead. The development image copies
its own configuration on first start, so edit that configuration as well. The
default is `0`; `99` is the project's convention for requesting full offload.
The bootstrap script accepts non-negative values. Device
access alone does not prove that inference is using the GPU: inspect startup
logs and verify with a real model on the intended host.

## Testing and assurance

Agent verification is split by dependency and execution cost:

- model-free contract and protocol tests use the `agent` CTest label;
- Docker, Kubernetes and optional LXC tests use dedicated sandbox labels;
- model-backed resident and end-to-end checks are separate from contract
  assurance;
- release packaging runs only after the configured release checks pass.

See [Agent Assurance](agent-assurance.md) for recorded results and known
limitations, and [Agent Build](agent-build.md) for reproducible local and
CI-compatible commands.

- [Host verification and bounded repair](agent-host-verification-and-repair.md):
  declared operation results, typed evidence anchors and bounded reflection
  repair; source implementation currently awaits compilation and verification.

## Configuration responsibility review

[Configuration responsibility corrections](configuration-responsibility-review.md) records the confirmed development execution correction, the preserved controls, and findings that require further investigation before implementation.
