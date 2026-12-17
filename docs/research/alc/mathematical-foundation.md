# Mathematical definitions and falsification contracts

For token t and boundary l, write `x[t,l+1] = x[t,l] + F[l](x[t,l], M[t,l])`. The state M includes attention/KV, position, sequence and execution history. `delta = after - before` is a within-operation residual, distinct from a difference between two interventions. Composition is state-dependent and generally noncommutative.

Geometric similarity, semantic equivalence, dynamic predictability and functional equivalence are separate observables. Define functional distance as `D(O(reference), O(candidate))` for a declared observable and task. Useful choices are downstream logits/distributions, host-verified tool correctness and multi-token outcomes. Small activation error alone does not bound any of these without a sensitivity bound.

## Implemented linear dynamics experiment

Fit training residual mean mu and centered residual SVD `Y = U S V^T`. At rank r, the fixed target encoder is `z_target = (delta - mu) V_r diag(sqrt(n-1)/S_r)`. Reject dimensions above sample rank or with near-zero singular values. This training covariance is identity up to numerical precision; it is not a full Gaussian constraint.

Normalize inputs using the training mean and a single training standard deviation. Learn linear `z_student = x_normalized W` and `z_predicted = z_student A`, minimizing latent MSE against the fixed teacher using full-batch Adam. Keep both seed and optimizer schedule fixed before evaluation. No base-model gradient is computed. A training-only ridge decoder maps target latents back to centered residuals for comparing methods in original activation coordinates. Decoder use is diagnostic and does not imply reconstruction is necessary for semantic knowledge.

The direct-objective ablation uses the same encoder/predictor dimensions, initialization, fixed decoder and optimization budget, but minimizes residual-coordinate error. Closed-form ridge and low-rank regressions help identify whether the neural objective adds value beyond capacity or optimization effects. This linear factorization has no automatic expressivity advantage over linear regression.

Effective rank is `exp(-sum p_i log p_i)`, where p is normalized squared singular values of centered observations. Singular spectra and student rank expose dimensional collapse. Whitened fixed targets prevent a jointly shrinking target solution, but do not prevent a student from failing to learn predictable dimensions. A low latent error is not sufficient when target variation or functional observability is absent.

## Research tests, not implemented guarantees

For local linearization, `F(x+d) ~= F(x)+J_F(x)d`. Estimate directional sensitivity with controlled finite differences or JVPs; do not form a dense Jacobian by default. Local low-rank approximations require held-out neighborhoods and independent functional probes.

For residual blocks A and B, parallelizing changes `B(x+A(x))` to `B(x)`. Its first-order interaction is `J_B(x) A(x)`. Small individual residuals, approximate commutativity, and small interaction are different conditions. None proves safe graph restructuring or preserves attention memory.

For speculative internal execution, require `C_predict + C_verify < p_accept C_full`, including rejected work, readback, rollback and synchronization. Recomputing the entire block for exact verification can remove the expected benefit. Token-level speculative sampling guarantees do not establish exact internal-state acceptance.

H1 is weakened by high held-out effective rank or poor retained variance at affordable ranks. H2 is weakened if learned prediction cannot beat mean/reuse/ridge on held-out scenarios. H3 is weakened if approximate execution loses functional quality or has no net benefit. H4 requires evaluation with the source model disabled; exporting a source-dependent encoder is insufficient. Report negative results and avoid combining semantic/dynamic/functional losses before each has independent evidence.
