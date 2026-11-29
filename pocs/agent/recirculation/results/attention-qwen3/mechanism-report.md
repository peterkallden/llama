# K/V mechanism reanalysis: frozen 7 -> 2 / write

Exploratory reuse of the same twelve cases. No new model runs, layer/dose/anchor selection or production changes.

## A. Overall effect

G = M_R - M_0; E_K = M_R - M_K; E_V = M_R - M_V; E_KV = M_R - M_KV; J = E_KV - E_K - E_V.

E > 0 only means restoration lowers the margin relative to full recirculation. Always inspect G too.

| Group | n | G mean | G median | Improved / worsened / unchanged |
| --- | ---: | ---: | ---: | --- |
| all | 12 | +0.035641 | +0.038042 | 9 / 3 / 0 |
| retrieval | 4 | +0.064685 | +0.063363 | 4 / 0 / 0 |
| update | 4 | -0.016220 | -0.014481 | 2 / 2 / 0 |
| distractor | 4 | +0.058457 | +0.044720 | 3 / 1 / 0 |
| improved | 9 | +0.082590 | +0.051891 | 9 / 0 / 0 |
| worsened | 3 | -0.105207 | -0.120605 | 0 / 3 / 0 |

## B. Operation and source coverage

The old-state endpoint and action endpoint are present for every matched head/query/arm. Full binding/action token spans are not available.
The action endpoint is a relevant target update only in update cases, a distractor update in distractor cases, and an inspection without movement in retrieval cases.
No missing mask is reconstructed from truncated top-three positions. No best head is selected. The query is the same frozen entity endpoint and all sixteen heads have equal weight.

## C-E. K, V and joint restoration

| Operation | Metric | Mean | Median | Positive / negative / zero |
| --- | --- | ---: | ---: | --- |
| all | E_K | +0.011761 | +0.019555 | 8 / 4 / 0 |
| all | E_V | +0.037273 | +0.027106 | 7 / 5 / 0 |
| all | E_KV | +0.003914 | +0.002662 | 7 / 5 / 0 |
| all | J | -0.045120 | -0.037986 | 5 / 7 / 0 |
| retrieval | E_K | +0.052943 | +0.042542 | 4 / 0 / 0 |
| retrieval | E_V | -0.007222 | -0.042401 | 2 / 2 / 0 |
| retrieval | E_KV | -0.006793 | +0.006264 | 3 / 1 / 0 |
| retrieval | J | -0.052514 | +0.008184 | 2 / 2 / 0 |
| update | E_K | -0.012530 | -0.003586 | 2 / 2 / 0 |
| update | E_V | +0.074760 | +0.059945 | 3 / 1 / 0 |
| update | E_KV | -0.000637 | -0.010482 | 2 / 2 / 0 |
| update | J | -0.062867 | -0.118103 | 1 / 3 / 0 |
| distractor | E_K | -0.005129 | +0.006330 | 2 / 2 / 0 |
| distractor | E_V | +0.044281 | +0.043102 | 2 / 2 / 0 |
| distractor | E_KV | +0.019172 | -0.030596 | 2 / 2 / 0 |
| distractor | J | -0.019979 | -0.008086 | 2 / 2 / 0 |
| improved | E_K | -0.001487 | +0.017858 | 6 / 3 / 0 |
| improved | E_V | +0.022822 | +0.009231 | 5 / 4 / 0 |
| improved | E_KV | +0.012040 | +0.004198 | 6 / 3 / 0 |
| improved | J | -0.009295 | +0.024477 | 5 / 4 / 0 |
| worsened | E_K | +0.051508 | +0.047686 | 2 / 1 / 0 |
| worsened | E_V | +0.080624 | +0.044981 | 2 / 1 / 0 |
| worsened | E_KV | -0.020464 | -0.079808 | 1 / 2 / 0 |
| worsened | J | -0.152597 | -0.147638 | 0 / 3 / 0 |

Positive J means joint restoration lowers the margin more than the sum of separate restoration effects; negative J means less. No ratio normalization is used.

| Operation | Positive G cases | K lowers margin among positive G | V lowers margin among positive G | K eliminates positive gain | V eliminates positive gain |
| --- | ---: | ---: | ---: | ---: | ---: |
| all | 9 | 6 | 5 | 2 | 3 |
| retrieval | 4 | 4 | 2 | 2 | 1 |
| update | 2 | 1 | 1 | 0 | 1 |
| distractor | 3 | 1 | 2 | 0 | 1 |

Counts use the positive-G cases in that row as denominator, not all cases. Eliminating gain requires M_restored <= M_0.

### Matched attention: all heads at the fixed read query

| Group | Mean action delta R-0 | Mean old delta R-0 | Mean action delta R-K | Max focus difference R-V |
| --- | ---: | ---: | ---: | ---: |
| all | +0.00060264 | +0.00000141 | +0.00028581 | 0.00000000 |
| retrieval | +0.00132426 | +0.00009003 | +0.00050840 | 0.00000000 |
| update | +0.00016874 | -0.00003467 | +0.00004487 | 0.00000000 |
| distractor | +0.00031492 | -0.00005112 | +0.00030416 | 0.00000000 |
| improved | +0.00071815 | +0.00004321 | +0.00031080 | 0.00000000 |
| worsened | +0.00025609 | -0.00012398 | +0.00021084 | 0.00000000 |

V-restoration sanity across all cases: maximum exported focus-probability difference 0.00000000, maximum entropy difference 0.00000000, identical top-three entries in all cases: True.
Complete attention rows were not archived; these checks cannot directly compare every unexported probability.

### Exploratory associations

| Group | G vs action attention delta | G vs old attention delta | E_K vs action attention removed by K |
| --- | ---: | ---: | ---: |
| all | +0.238818 | +0.169818 | +0.124692 |
| retrieval | +0.911659 | -0.294547 | +0.203284 |
| update | +0.608337 | +0.127328 | -0.654779 |
| distractor | -0.685944 | +0.417046 | +0.707129 |
| improved | +0.067580 | -0.159506 | +0.275077 |
| worsened | -0.111081 | -0.876924 | -0.380804 |

These are case-level descriptive Pearson correlations, not independent causal tests. G and E share M_R algebraically. Outcome groups are defined after seeing G. Four cases per operation and correlated templates do not establish generalization.

## F. Next independent test

See the [separate prospective follow-up protocol](../../attention-mechanism-protocol.md). The present cases are diagnostic history and cannot verify a trigger.

## Per-case signed effects

| Case | Operation | M_0 | M_R | G | E_K | E_V | E_KV | J |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| attn-evaluation-0-0-retrieval | retrieval | +8.816700 | +8.904892 | +0.088193 | +0.116408 | +0.183718 | +0.042377 | -0.257750 |
| attn-evaluation-0-0-update | update | -1.216621 | -1.182023 | +0.034598 | +0.017858 | +0.074908 | +0.004198 | -0.088568 |
| attn-evaluation-0-0-distractor | distractor | +9.586864 | +9.862708 | +0.275844 | +0.023402 | +0.134018 | +0.217690 | +0.060270 |
| attn-evaluation-0-1-retrieval | retrieval | +8.164228 | +8.202762 | +0.038534 | +0.063832 | -0.094033 | +0.001125 | +0.031326 |
| attn-evaluation-0-1-update | update | -5.562317 | -5.625876 | -0.063559 | -0.025029 | +0.044981 | -0.127686 | -0.147638 |
| attn-evaluation-0-1-distractor | distractor | +8.682033 | +8.550576 | -0.131456 | +0.047686 | -0.003479 | -0.079808 | -0.124016 |
| attn-evaluation-1-0-retrieval | retrieval | -0.565594 | -0.445812 | +0.119781 | +0.021252 | -0.127804 | -0.082075 | +0.024477 |
| attn-evaluation-1-0-update | update | +3.710218 | +3.794905 | +0.084686 | -0.174813 | -0.021222 | -0.025163 | +0.170872 |
| attn-evaluation-1-0-distractor | distractor | +0.416381 | +0.468272 | +0.051891 | -0.010743 | +0.089683 | +0.011077 | -0.067864 |
| attn-evaluation-1-1-retrieval | retrieval | +2.419857 | +2.432088 | +0.012231 | +0.010280 | +0.009231 | +0.011402 | -0.008109 |
| attn-evaluation-1-1-update | update | +6.417001 | +6.296396 | -0.120605 | +0.131866 | +0.200371 | +0.146101 | -0.186136 |
| attn-evaluation-1-1-distractor | distractor | +4.334188 | +4.371738 | +0.037550 | -0.080862 | -0.043099 | -0.072269 | +0.051692 |

Raw margins and all per-head endpoint changes are in the adjacent CSV tables. Undefined correlations remain null with a reason in JSON. Hashes bind the trace, dataset, manifest and frozen selection to the original evaluation.
