# ADR 0015: Twelve-update continual stream outcomes

Status: measured bounded checkpoint complete; no production activation or automatic checkpoint selection.

The [registered longer protocol](../continual-long-stream-protocol.md) and [full results](../results/2026-12-17-continual-long-stream.md) extend the short reused-data study to twelve updates on new numeric contexts within the same eight task families. The native token-budget failure was corrected in a new registration before learning, preserving the failed attempt. All model weights, numerical methods, rank-8 budgets, replay configuration and evaluation rules remain frozen.

All 48 updates pass publication/restart/rollback controls; all 30 native downstream processes and 34,560 comparisons complete with exact reference controls and unchanged bound inputs. Old answer choices remain unchanged at every stage. Both learners finish at 70/96 versus frozen 69/96 on Qwen3 stream cases, and 65/96 versus frozen 66/96 on Qwen2.5. Final held-out choices return to frozen: 22/32 and 24/32 respectively. Temporary Qwen2.5 held-out improvements reach 26/32 and later disappear; Qwen3 has temporary stage-5 regressions. All intermediate corrections/regressions are retained, and none becomes a selected winner from consumed evaluation data.

Replay's shorter-study geometric retention finding does not hold uniformly after twelve updates: final old Qwen3 MSE is higher with replay than without, while Qwen2.5 is lower with replay. Endpoint and continuation KL have different tradeoffs, and lower geometric error does not establish more correct answers. Preserve both controls and report actual KL, external correctness and bytes independently. No extra acceptance limits, sensitivity gate, production promotion or broad forgetting/generalization claim is introduced.

This completes the bounded new-context twelve-update research checkpoint, not a production knowledge lifecycle, adaptive capacity mechanism or standalone student. The original model remains necessary for internal inputs and reference observations. Broader nonstationary/task-family validation and a separately reviewed observer/request-boundary integration remain open.
