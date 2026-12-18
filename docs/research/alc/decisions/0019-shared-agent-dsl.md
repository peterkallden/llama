# ADR 0019: Use the existing agent DSL seam for reference learning

Status: implemented and model validation complete; see [results](../results/2026-12-18-shared-dsl.md).

The user confirmed compact DSL as the normal model-facing interface. The historical JSON study proves machinery under its recorded inputs, but does not establish representativeness for that interface. Keep its artifacts and negative/format observations as historical evidence.

Share the existing tool-presentation transformation and catalog model projection between production callers and ALC. Reuse the existing schema-aware output codec. Do not fork prompts, infer dialect from task meaning, discard replay, rewrite forced-JSON source prompts or change generic numerical objectives.

Require explicit source selection and format/projection declarations for the new study. Preserve already-prepared generation messages without duplicate instructions. Keep profile/registry authorization and actual tool side effects outside the research adapter.

See [contract and reproduction](../shared-agent-dsl.md). An actual reference/learning/downstream check is required before claiming that this integration works with the local model; representativeness of the entire production workload remains a separate data question.

The initial execution receipt exposed an existing support-predicate defect: the valid model directive `measure` was rejected because its host field is `measures`. Fix this generic alias check at the codec boundary, preserve all other schema/authority gates, and require complete selected tool views for new raw DSL learning. The initial incomplete-view experiment is invalid and excluded; corrected reference collection starts from unchanged v18.
