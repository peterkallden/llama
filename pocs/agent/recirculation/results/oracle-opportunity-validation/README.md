# Oracle opportunity implementation verification

This folder contains functional verification, not an independent opportunity
result. The scientific full batch has not run model inference.

- 15 CTests passed: 14 recirculation-labelled tests plus generic KV access.
- Five dedicated Python contracts cover oracle/control budget parity, abstention,
  tie/epsilon behavior, negative A-to-B transfer, scenario resampling, input seals,
  incomplete/duplicate grids and shared-baseline validation.
- The real Qwen3 tokenizer accepted all 144 full-batch formulations, anchors and
  continuation prefixes without any forward decode. See `full-preflight.jsonl`.
- The separate historical A/B smoke completed eight candidate cells and 32 scored
  arms, and generated the validated JSON/Markdown/CSV report with exit 0.
- All four A candidates exactly reproduce their previous token scores and actual
  attention observations (max token-score difference 0). B is only a paraphrased
  functional fixture and is never counted as independent scientific evidence.
- Shared baseline and identity differences are 0; maximum treatment/control patch
  norm difference is about 3.59e-7, below the predeclared 1e-4 tolerance.
- The model SHA256, binary SHA256, source archive and sealed inputs are retained.

The full prepared batch is at [data/oracle-opportunity](../../data/oracle-opportunity/).
It contains 24 scenarios, 72 semantic pairs, 144 formulations and 576 candidate
cells. Its manifest SHA256 is
`a6180494cbb75c10bc86c6374919b2ad2d9f9440d96f3cd3e07e9df698cc6aa0`.

See the [frozen protocol and run instructions](../../oracle-opportunity.md).
The default full CPU run can take hours. Only the small historical smoke and the
tokenization-only full-batch preflight were executed for this implementation.
