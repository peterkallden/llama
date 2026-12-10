# Configuration responsibility corrections

## Confirmed implementation scope

Host lifecycle adapters are reusable execution capabilities for already authorized
sources. Project unit, configuration and CMake configure preset are per-run choices
on development.build, bound to its required source snapshot and existing operation
review. They do not update source registration or require profile promotion.
Legacy named targets and stored development specifications remain compatible.

Example: development.build with target=cmake-adapter, unit=nested/CMakeLists.txt,
preset=linux-debug and source_snapshot_ref=<issued snapshot URI>. The host still
chooses the backend, executable, image, mount scope, network and resource limits.
A Docker-compatible Podman executable can be configured at that host boundary.
Installing Podman alone does not configure this capability.

Discovery reports compatible adapters separately from manifest candidates. It
reports adapter availability, not toolchain readiness or execution success.
Project build files execute code and remain subject to the existing execution
policy, source authority and any configured operation review.

## Corrected analysis list

- Implement shared host lifecycle capability plus per-run project choices.
- Preserve source authorization, operation reviews and execution receipts.
- Preserve saved source defaults: explicit per-call source selection already exists.
- Do not change workflow authority based on ambiguous documentation alone.
- Do not change research supports semantics without tracing its model-inference
  assessment and final verification paths.
- Analysis-provider discovery is a separate follow-up; this change does not
  reclassify language-server process execution as an unrestricted read.
- Correct context.resolve omitted_sections when a retained section is replaced
  by an output-budget omission marker.

## Scope and limits

CMake configure presets are passed to CMake, which resolves inheritance. The
build directory stays in the disposable workspace; configure preset binaryDir
is overridden. Build/test preset selection is not added. Cargo supports custom
profile names; .NET uses the requested configuration. Dependency acquisition
continues under existing host network policy. No automatic installation or
permission expansion is introduced.

## Verification

The CPU/Cozo/ccache daemon build and seven CTests passed. The functional fixtures
exercise CMake configure-preset use, Cargo custom-profile use, .NET, and failure
reporting. See [validation](validation/lifecycle-run-spec/README.md). Live Luna
and Podman integration were not part of that initial check. Subsequent
[reference repair](validation/plan-binding-repair/README.md) and
[policy/sandbox validation](validation/local-policy-sandbox/README.md) record
source-bound Luna/web/Podman tests and their limits.
