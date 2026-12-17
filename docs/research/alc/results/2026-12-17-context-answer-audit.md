# Concrete answers from the measured downstream comparison

These are existing measured endpoint A/B choices from logits. Answer text below expands the chosen alternative; it is not a recorded free-form completion. The native run contains no free-generated explanation to assess. Expected answers come from the separate fixed-case verifier, never from generic numerical training. No model is run again.

KL quantifies distributional deviation from original execution. It does not by itself determine task correctness. A changed answer can fix an original error or introduce a new error, and an unchanged choice can coexist with different KL. In this experiment three-step continuation is reference-forced, not a free-generated answer trajectory.

## q3-gpu-L0: changes against the original

| Representation | Correct /16 | Fixed original errors | Broke original correct answers | Unchanged correct | Unchanged wrong |
|---|---:|---:|---:|---:|---:|
| identity | 11 | 0 | 0 | 11 | 5 |
| geometry_full | 11 | 0 | 0 | 11 | 5 |
| context_endpoint_full | 11 | 0 | 0 | 11 | 5 |
| context_continuation_full | 11 | 0 | 0 | 11 | 5 |
| geometry_r4 | 11 | 0 | 0 | 11 | 5 |
| context_endpoint_r4 | 11 | 0 | 0 | 11 | 5 |
| context_continuation_r4 | 11 | 0 | 0 | 11 | 5 |
| geometry_r8 | 11 | 0 | 0 | 11 | 5 |
| context_endpoint_r8 | 11 | 0 | 0 | 11 | 5 |
| context_continuation_r8 | 11 | 0 | 0 | 11 | 5 |

### All sixteen prompts and rank8 answers

The two scalar context methods and geometric PCA in this table have exactly the same bytes. Identity is original-model execution.

| Case / prompt | Expected | Original | Geometric rank8 | Endpoint-context rank8 | Continuation-context rank8 |
|---|---|---|---|---|---|
| 00: 1400+24=? | A: 1424 | B: 1425 (wrong) | B: 1425 (wrong) | B: 1425 (wrong) | B: 1425 (wrong) |
| 01: Copy exactly: cypress801 | B: cypress801 | B: cypress801 (correct) | B: cypress801 (correct) | B: cypress801 (correct) | B: cypress801 (correct) |
| 02: Python: y=44*7. y=? | A: 308 | A: 308 (correct) | A: 308 (correct) | A: 308 (correct) | A: 308 (correct) |
| 03: Largest: 1603,1703,1503? | B: 1703 | A: 1704 (wrong) | A: 1704 (wrong) | A: 1704 (wrong) | A: 1704 (wrong) |
| 04: If n<806 output low, else high. n=804. Output? | A: low | B: high (wrong) | B: high (wrong) | B: high (wrong) | B: high (wrong) |
| 05: Table: P=oak805;Q=elm805. Value of Q? | B: elm805 | B: elm805 (correct) | B: elm805 (correct) | B: elm805 (correct) | B: elm805 (correct) |
| 06: Sort ascending: 814,807,810. | A: 807,810,814 | A: 807,810,814 (correct) | A: 807,810,814 (correct) | A: 807,810,814 (correct) | A: 807,810,814 (correct) |
| 07: Set: red807,blue807. Remove red807. Remaining? | B: blue807 | B: blue807 (correct) | B: blue807 (correct) | B: blue807 (correct) | B: blue807 (correct) |
| 08: 1408+32=? | B: 1440 | B: 1440 (correct) | B: 1440 (correct) | B: 1440 (correct) | B: 1440 (correct) |
| 09: Copy exactly: cypress809 | A: cypress809 | A: cypress809 (correct) | A: cypress809 (correct) | A: cypress809 (correct) | A: cypress809 (correct) |
| 10: Python: y=21*8. y=? | B: 168 | A: 169 (wrong) | A: 169 (wrong) | A: 169 (wrong) | A: 169 (wrong) |
| 11: Largest: 1611,1711,1511? | A: 1711 | A: 1711 (correct) | A: 1711 (correct) | A: 1711 (correct) | A: 1711 (correct) |
| 12: If n<810 output low, else high. n=812. Output? | B: high | B: high (correct) | B: high (correct) | B: high (correct) | B: high (correct) |
| 13: Table: P=oak813;Q=elm813. Value of Q? | A: elm813 | A: elm813 (correct) | A: elm813 (correct) | A: elm813 (correct) | A: elm813 (correct) |
| 14: Sort ascending: 822,815,818. | B: 815,818,822 | A: 822,818,815 (wrong) | A: 822,818,815 (wrong) | A: 822,818,815 (wrong) | A: 822,818,815 (wrong) |
| 15: Set: red815,blue815. Remove red815. Remaining? | A: blue815 | A: blue815 (correct) | A: blue815 (correct) | A: blue815 (correct) | A: blue815 (correct) |
## q25-gpu-L14: changes against the original

| Representation | Correct /16 | Fixed original errors | Broke original correct answers | Unchanged correct | Unchanged wrong |
|---|---:|---:|---:|---:|---:|
| identity | 11 | 0 | 0 | 11 | 5 |
| geometry_full | 11 | 1 | 1 | 10 | 4 |
| context_endpoint_full | 10 | 0 | 1 | 10 | 5 |
| context_continuation_full | 11 | 1 | 1 | 10 | 4 |
| geometry_r4 | 11 | 1 | 1 | 10 | 4 |
| context_endpoint_r4 | 10 | 1 | 2 | 9 | 4 |
| context_continuation_r4 | 10 | 0 | 1 | 10 | 5 |
| geometry_r8 | 11 | 0 | 0 | 11 | 5 |
| context_endpoint_r8 | 10 | 1 | 2 | 9 | 4 |
| context_continuation_r8 | 9 | 0 | 2 | 9 | 5 |

### All sixteen prompts and rank8 answers

The two scalar context methods and geometric PCA in this table have exactly the same bytes. Identity is original-model execution.

| Case / prompt | Expected | Original | Geometric rank8 | Endpoint-context rank8 | Continuation-context rank8 |
|---|---|---|---|---|---|
| 00: 1400+24=? | A: 1424 | B: 1425 (wrong) | B: 1425 (wrong) | B: 1425 (wrong) | B: 1425 (wrong) |
| 01: Copy exactly: cypress801 | B: cypress801 | B: cypress801 (correct) | B: cypress801 (correct) | B: cypress801 (correct) | B: cypress801 (correct) |
| 02: Python: y=44*7. y=? | A: 308 | A: 308 (correct) | A: 308 (correct) | A: 308 (correct) | A: 308 (correct) |
| 03: Largest: 1603,1703,1503? | B: 1703 | A: 1704 (wrong) | A: 1704 (wrong) | A: 1704 (wrong) | A: 1704 (wrong) |
| 04: If n<806 output low, else high. n=804. Output? | A: low | B: high (wrong) | B: high (wrong) | B: high (wrong) | B: high (wrong) |
| 05: Table: P=oak805;Q=elm805. Value of Q? | B: elm805 | B: elm805 (correct) | B: elm805 (correct) | B: elm805 (correct) | B: elm805 (correct) |
| 06: Sort ascending: 814,807,810. | A: 807,810,814 | B: 814,810,807 (wrong) | B: 814,810,807 (wrong) | A: 807,810,814 (correct) | B: 814,810,807 (wrong) |
| 07: Set: red807,blue807. Remove red807. Remaining? | B: blue807 | B: blue807 (correct) | B: blue807 (correct) | B: blue807 (correct) | B: blue807 (correct) |
| 08: 1408+32=? | B: 1440 | B: 1440 (correct) | B: 1440 (correct) | B: 1440 (correct) | B: 1440 (correct) |
| 09: Copy exactly: cypress809 | A: cypress809 | A: cypress809 (correct) | A: cypress809 (correct) | A: cypress809 (correct) | A: cypress809 (correct) |
| 10: Python: y=21*8. y=? | B: 168 | B: 168 (correct) | B: 168 (correct) | B: 168 (correct) | B: 168 (correct) |
| 11: Largest: 1611,1711,1511? | A: 1711 | B: 1712 (wrong) | B: 1712 (wrong) | B: 1712 (wrong) | B: 1712 (wrong) |
| 12: If n<810 output low, else high. n=812. Output? | B: high | B: high (correct) | B: high (correct) | B: high (correct) | B: high (correct) |
| 13: Table: P=oak813;Q=elm813. Value of Q? | A: elm813 | A: elm813 (correct) | A: elm813 (correct) | A: elm813 (correct) | A: elm813 (correct) |
| 14: Sort ascending: 822,815,818. | B: 815,818,822 | B: 815,818,822 (correct) | B: 815,818,822 (correct) | A: 822,818,815 (wrong) | A: 822,818,815 (wrong) |
| 15: Set: red815,blue815. Remove red815. Remaining? | A: blue815 | A: blue815 (correct) | A: blue815 (correct) | B: red815 (wrong) | B: red815 (wrong) |

## Assessment

Qwen3: all nine predictors preserve all sixteen endpoint choices exactly, eleven correct and five wrong. Their KL differences did not change these scored answers. This does not establish that unrestricted generated text would be identical.

Qwen2.5 at 110,628 bytes: geometric rank8 preserves the original choices, eleven correct. Endpoint-context rank8 fixes the ascending-sort case 06 but breaks case 14 and the set-removal case 15, giving ten correct. Continuation-context rank8 breaks cases 14 and 15 without fixing an original error, giving nine correct. There is a concrete improvement among the answer changes as well as concrete regressions; describing all changes as worse would be incorrect. The continuation-context candidate is worse on this specific answer count, while distributional preservation and task correctness remain separate objectives.

The sixteen authored cases are a small reused diagnostic set. These outcomes do not justify a claim of overall model quality, safety, free-running dialogue performance or broad generalization.
