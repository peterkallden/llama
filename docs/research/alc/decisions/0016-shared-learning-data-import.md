# ADR 0016: One shared ALC material pool

Status: data-ingestion implementation and first actual import complete; no training or production activation.

The user selected a simpler design with a single ALC regardless of namespace. The [importer](../learning-data-import.md) therefore keeps namespace only as source provenance. The existing offline corpus builder/worker formats and FlyDelta resource catalogue/blob format are reused. It creates no per-namespace learner, parallel production database or new learning gate.

The actual import stages 276 historical model/smoke records from existing stores: 161 teaching relations, 106 layer-input contrasts and nine positive captures. Of these, 262 are readable for study, including 138 teaching context triples and nine positive-only contexts. Fourteen retain unavailable verifier references and are reported as blocked. Eleven declared semantic groups and both source namespaces feed the same pool. No producer partition is overwritten; source resource material remains unassigned. Original source stores are read through consistent copies and content-addressed payloads are verified.

Source availability, source approval and training readiness remain distinct. Positive-only material retains its existing non-learning authorization; cross-context layer-input trajectories are not relabeled as same-operation FFN residuals. The current residual trainer is unchanged and no learner is activated. C++-generated SFT/DPO corpus fixtures verify format interoperability and remain separate from the real import.

The next implementation boundary is binding this source material to explicit teacher-data targets and study partitions. Growth, training, daemon integration and standalone execution are not claimed by this import.
