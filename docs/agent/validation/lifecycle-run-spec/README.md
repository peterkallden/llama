# Shared lifecycle adapters and per-run project choices

CPU/Cozo/ccache daemon build passed. Seven CTests passed without skips; see
ctest.txt. Coverage includes legacy target behavior, a newly approved source
with no development profile seeing a host lifecycle adapter, per-run nested
unit/configuration resolution, source traversal rejection, starter v60, and
context omission counting. Functional CMake, Cargo and .NET fixtures cover
configure/build/test and retained stage failures in disposable workspaces.
CMake additionally requires a project configure preset to succeed; Cargo runs
a project-defined profile named poc. No external dependencies are installed.

The host still supplies the backend, executable, image and execution limits.
A shared adapter does not prove that these are configured or ready. Sources
remain authorized separately; generic lifecycle calls require a unit and a
source snapshot, and run through existing execution/review policy. Existing
saved specifications and source-scoped legacy targets remain compatible.

No new Luna turn, live Podman container test, production restart or deployment
is claimed. The functional driver fixtures run local toolchains. Host adapter
exposure is covered by the source-binding contract; this does not establish a
live model's ability to select the new arguments. Existing imported methodology
must be refreshed to starter v60 before a live model evaluation.
