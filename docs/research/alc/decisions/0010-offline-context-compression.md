# ADR 0010: Reuse recorded data for equal-budget context-weighted compression

Status: offline comparison complete; no new model execution.

## Scope

The user requested a comparison of geometric and simple context-dependent weighting at the same size, with behavior preservation versus bytes as the objective. They then requested using existing data instead of rerunning model tests. We therefore reuse reference activations, response curves and previously measured outputs. Base700 remains reserved and unused. No model weights or production inference change.

The [implementation](../context-compression-offline.md) separates a generic numerical sample-weighted projection from experimental context-weight extraction. The new scalar context gain is estimated on fitting16 at a common fitting-derived relative radius. Positive weights have mean one. Direct and continuation objectives both run without selecting a method from final outcomes or requiring superiority against another sensitivity estimator. Shared rank4/rank8 FP32 budgets are 40,980/73,764 bytes for Qwen3 L0 and 61,460/110,628 bytes for Qwen2.5 L14. Full regression is a separate size reference. Training-only weights do not add inference parameters.

## Evidence

The [results](../results/2026-12-17-context-compression-offline.md) contain 18 saved artifacts: geometric, endpoint-context and continuation-context variants at two compact ranks and full size across two model/layer scopes. Offline fitting and diagnostics take 84.798 seconds with zero reference-model executions. Every geometric refit reproduces all old FP32 parameters exactly, and its activation MSE agrees with the recorded native replacement states. Actual measured Pareto analysis is replayed unchanged from the prior outputs. The new numerical equations are checked against the direct weighted ridge solution and known PCA directions; the new files pass type checking. Existing model tests and the whole test suite were not rerun.

The observed results are mixed. For Qwen2.5 rank8, continuation-context weighting reduces reused-final activation MSE from 0.0057708493 to 0.0057022901, approximately 1.188%, at identical 110,628 bytes. Its estimated continuation KL decreases from 0.0016565490 to 0.0016435996, approximately 0.782%. For Qwen3 both compact ranks have higher geometric reconstruction error under both context objectives. Full regression differences are very small.

New scalar-weighted representations have **estimated**, not measured, KL. For the Qwen2.5 rank8 geometric control, actual continuation KL is 0.0017373276 versus forecast 0.0016565490. The forecast discrepancy is approximately 0.0000808, about 6.24 times the new candidate's forecast decrease of 0.00001295. This ratio is descriptive, not a bound or proof about the new representation. It prevents promoting a small forecast improvement into an unsupported actual-behavior claim.

## Consequence

Existing observed frontiers remain valid on their original data and objectives. Prior spatially weighted methods are not renamed as the new scalar-weighted learners. Reweighting old KL values is not an exact simulation of a newly trained predictor. New forecasts are never included in the actual measured Pareto frontier, and no acceptance limits/winner are invented.

Reused base800 contexts provide diagnostic data, not a new independent validation after method adaptation. No blanket compression failure or success follows from forecast comparisons. If exact behavior for these new artifacts is needed later, execute only their new replacement states downstream; existing reference captures and sensitivity profiles need not be recollected. That execution is outside this completed offline activity.
