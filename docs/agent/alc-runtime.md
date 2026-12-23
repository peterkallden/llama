# ALC runtime activation

ALC has an independent, default-disabled daemon startup toggle. Learning,
publication in the version store, export and inference activation are separate
operations. No learner publication changes a running model context.

## Export an existing published sideband

The exporter reuses the continual learner's version, manifest and parameter
verification. It accepts a factorized FFN residual predictor; it does not train
or activate anything and does not change the original model.

```sh
python3 pocs/agent/alc/export_runtime.py \
  --store /srv/llama/alc/sideband \
  --output /srv/llama/alc/deployments/v00000003.json
```

Keep the returned `artifact_sha256`. The native loader verifies that digest,
the original GGUF SHA-256, architecture, width, layer, rank, dimensions, finite
parameters and positive normalization scale. It bounds artifact and parameter
sizes. The deployment envelope is JSON, so its disk size exceeds the FP32
parameter size; it is parsed once and the runtime retains tensors and small binding metadata.
Deployment files should be immutable, local, host-owned files.

## Configure the daemon

Add this to the existing host configuration, using absolute deployment paths:

```json
{
  "runtime": {
    "adaptation": {
      "alc": {
        "enabled": false,
        "artifact": "/srv/llama/alc/deployments/v00000003.json",
        "artifact_sha256": "<64-character lowercase SHA-256 returned by the exporter>"
      }
    }
  }
}
```

Set `enabled` to `true` and restart to activate that exported version. The host
requires a named `server-context` generation profile in the model catalog. ALC
applies only to the selected `model.profile`, or the catalog default profile
when none is selected. Other generation profiles and embedding models remain
unmodified. Disabling ALC and restarting restores original-model execution.
This toggle is wired into the daemon, not standalone CLI/MCP inference.
Use the configured daemon for ALC inference.

All three ALC configuration fields are restart-required; config reload cannot
replace parameters underneath active requests or cached KV state.

When disabled, deployment paths are inert: no ALC file is opened, no model
hash is computed for ALC, no adapter tensors are allocated and the original
model graph is constructed. Enabled artifact errors fail model initialization;
there is no silent fallback to reference execution. A successful activation
logs its version, artifact digest and layer at INFO level. With
`LLAMA_AGENT_RESIDENT_TRACE=1`, the `alc-bound` event records the same identity
even when normal INFO messages are filtered.

## Execution and supported scope

The first integration supports the existing Qwen2 dense FFN residual boundary
(including the Qwen2.5 model used in our experiments), FP32 factorized
predictors, and normal text generation on the resident server-context backend.
It is not a general claim of support for Phi, MoE, multimodal or HTTP models.

For each token at the bound layer:

```text
normalized = (ffn_input - input_mean) / input_scale
latent     = encoder * normalized + encoder_bias
residual   = decoder * latent + target_mean
layer_out  = ffn_input + residual
```

The native GGML graph replaces that layer's FFN computation. All attention,
other layers and output processing remain part of the original model. It uses
backend scheduling, not Python, tensor-readback callbacks or per-token file
access. Each token/sequence is a separate matrix column; there is no mutable
sideband hidden state shared across slots. The immutable parameters outlive
all graphs in their resident context. Original GGUF tensors are never written.
This is not a standalone encoder/decoder model.

The original reference path remains available with ALC disabled or through a
separate unmodified model profile/process. Simultaneous FlyDelta execution,
model overlays, reference activation capture, recirculation and multimodal
projection are rejected in this first integration. Internal intervention and
reference-scoring requests are rejected on an ALC context, including programmatic
calls. Collect original-reference learning data in a separate ALC-disabled
context; adapted activations must not be labelled as original-reference data.
Ordinary learning observations may be collected with ALC enabled using
`adaptation.capture` and `collection_allowed`. They retain their actual ALC
execution identity and remain subject to separate qualification. See
[Shared learning ingress](learning-ingress.md).

## Validation and interpretation

Model-free checks cover configuration/defaults/round trips, deployment export
and layout, batch-column numerical evaluation, invalid artifacts and bindings.
The controlled model smoke checks native prediction against the Python
predictor, reference restoration, resident-host activation and request isolation.

Earlier experiments approximated selected sites on a reference trajectory.
Production activation applies the predictor repeatedly, including during
prefill and token generation, so those results do not establish production
answer quality. This toggle is an explicit opt-in integration, not an automatic
promotion of the current experimental artifact. A deployment needs its own
multi-token behavior evaluation. Replacing an FFN in the graph does not by
itself establish an end-to-end speed or memory improvement: original weights
remain loaded, and CPU/GPU placement and transfer overhead still matter.

## Verified integration snapshot (2026-12-22)

- Five focused CTests passed, with no failures or skips.
- Daemon, CLI and MCP production consumers rebuilt; all three executable
  dependency/relocation checks passed.
- Qwen2.5-1.5B Q4_K_M ran with 23 layers offloaded to the NVIDIA GeForce 920MX.
- The native probe compared 15,360 activation values across one prefill batch
  and six subsequent decode steps. Native versus Python predictor error was
  1.8821e-6 RMS, 1.7757e-7 relative RMS and 1.2207e-4 maximum absolute error.
  These measure implementation parity, not approximation error against the
  original FFN.
- Disabled and restored reference logits were bitwise identical for the probe.
  Active predictor logits differed from the reference.
- Resident-host single and two-sequence batch generation passed, including
  repeated requests and rejection of additional internal interventions in both
  scalar and batch paths.
- Fresh isolated daemon runs completed with ALC off and on. Only the on run
  emitted `alc-bound` for `v00000003`, layer 14 and the exported artifact hash.
- The frozen original GGUF SHA-256 remained
  `1adf0b11065d8ad2e8123ea110d1ec956dab4ab038eab665614adba04b6c3370`.
- The tested predictor contains 110,628 bytes of FP32 parameters; its JSON
  deployment envelope occupies 784,445 bytes on disk.

For the ordinary greeting prompt "Write a greeting in one short sentence.",
the off run returned "Hello! How can I assist you today?" and the on run
returned "Hello!". Sampling was not controlled between those daemon runs;
these examples demonstrate completed requests, not a causal quality ranking.
The literal-format host probes separately produced "Hello" and "7" under
explicit grammars and must not be interpreted as learned task competence.

No ordinary user configuration was activated. The deployed test version was
exported from the existing published learner snapshot; no new training was
performed for this integration.
