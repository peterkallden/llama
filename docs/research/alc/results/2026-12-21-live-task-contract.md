# Registered ALC task contract — 2026-12-21

Connected host-registered per-turn learning contracts to the existing native FlyDelta dataset-operation oracle. The daemon uses this adapter when `learning_contract_provider` is present and an explicit `learning_behavior_verifier` is absent. Existing custom verifiers retain precedence. No model/client approval field is introduced.

The application resolves the expected decision independently from the original turn. Contracts bind namespace, session and turn identity, task/family, independent evidence, source classification and producer partition. Scope identities do not create separate learners. This initial adapter supports the dataset-operation semantic contract at revision `v1`; missing or unsupported contracts cannot approve material.

## Concrete controlled checks

The expected operation is `sum(amount)` grouped by `region` on `dataset://local/sales`.

| Candidate / condition | Tool success fixture | Host verdict |
| --- | --- | --- |
| `sum(amount)` grouped by `region` | Success | Known, pass |
| `max(amount)` grouped by `region` | Success | Known, fail |
| Contract belongs to another turn | Success | Unknown |
| Missing expected contract | Success | Unknown |

These are native integration fixtures with controlled inference and execution receipts, not an actual LLM or dataset-computation run. The native assertions use the production semantic oracle rather than a test-only equality verifier.

The full controlled producer path exports one unapproved diagnostic failure and one host-verified positive recovery, retaining the failed-context link. ALC import preserves the independent sum expectation, `v1` revision and explicit evaluation partition. The positive remains pending `bound_verification_missing` until fresh frozen-reference execution. No matched control or natural-production provenance is fabricated.

## Validation

- Native daemon seam test passed, including semantic mismatch and cross-turn contract rejection.
- Both native-export to Python-import tests passed.
- All 9 selected CTests passed: runtime routing, daemon seams, learning worker and six ALC checks.
- Python type checks and `git diff --check` passed.
- CLI, daemon, MCP server and affected native targets rebuilt successfully.

The host application must supply a grounded contract for its actual task. This adapter does not infer arbitrary user intent, prove arbitrary business outcomes or judge a subsequent natural-language answer. No new training, model-quality experiment, deployment or original-weight change occurred.
