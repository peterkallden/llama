# Tokenwise recirculation PoC

## Oracle Opportunity Test (completed; current search closed)

The locked Qwen3 full run completed with exit 0: 144 formulations, 72 A/B pairs
and 576 candidate cells. Recirculation's label-based oracle gain was +0.158739;
the equally budgeted norm-matched control gave +0.158740. Their paired difference
was -0.000001, with a 95% scenario-bootstrap interval spanning zero.
A-label-selected recirculation transferred to B gave +0.000082 mean gain
(31 positive, 31 negative, 10 near zero); its interval also spans zero.

There is no demonstrated specific or transferable margin benefit in this tested
configuration, and no basis for automatic FlyDelta steering. This is not an
equivalence claim or a global rejection of Recirculation. Close this search,
retain the infrastructure, and require information-specific benefit before
another large sweep. See the [findings, limitations and future research gates](results/oracle-opportunity-qwen3/README.md),
[full results](results/oracle-opportunity-qwen3/report.md),
[locked protocol and reproduction commands](oracle-opportunity.md),
[sealed inputs](data/oracle-opportunity/manifest.json) and
[earlier implementation verification](results/oracle-opportunity-validation/README.md).

## Independent retrieval replication

The locked 36-case replication is complete: the earlier retrieval pattern did
not reproduce. Retrieval mean G was +0.0062 (6/12 positive) and mean E_K -0.0554
(4/12 positive); both primary intervals include zero. K-restored mean G_K was
+0.0616. The four retrieval categories are 2/4/2/4, with no near-zero cases.
See the [complete findings and evidence](results/retrieval-replication-qwen3/README.md)
and [frozen replication protocol](retrieval-replication.md). This supersedes the
earlier broader prospective proposal as the completed next experiment, preserves
all historical results and does not introduce a FlyDelta policy.


## Offline K/V mechanism reanalysis

The frozen 7 -> 2/write arm has been reanalyzed without new inference. See the
[operation-specific signed effects and all cases](results/attention-qwen3/mechanism-report.md)
and the [analysis contract and prospective hypotheses](attention-mechanism-protocol.md).
Retrieval improved 4/4 (+0.0647 mean G), target update 2/4 (-0.0162), and distractor
update 3/4 (+0.0585). Positive restoration effects must always be read alongside G.
Full semantic attention masks are unavailable; endpoint observations are retained
per head, with no post-hoc head selection or production policy change.

## Attention read-opportunity diagnostic

The new local study observes actual non-fused attention rows and compares three
intervention times with write-position K/V restoration controls. See
[the protocol, integration contracts and run instructions](attention-study.md).
The complete 12-case, 72-cell Qwen3 evaluation is recorded in
[the result table](results/attention-qwen3/evaluation-report.md). The 7 -> 2
write-position arm improved 9/12 cases (+0.0356 mean margin); the read-trigger
hypothesis was not established. All cases, controls and negative results are retained.


## Generic logical KV access and KV Functional Trace

The experimental C++ extension is documented at the declarations in
`include/llama-kv-access.h` and is installed with llama's headers. It exposes
capability, capture, restore, metadata and diagnostic value export. The opaque
snapshot owns native bytes; no tensor/cell pointers or serialized-cache offsets
are exposed. Model lifetime must cover snapshot use. Capture requires a
successful completed decode and exclusive context ownership. The facade
synchronizes access but is not a concurrent-decode lock.

The cache adapter and facade are separate implementation files. Existing code
only supplies an optional memory capability (default unsupported), cache member
declarations and build/header registration. The hot decode/attention graph and
existing cache serialization paths are unchanged. The interface has no FlyDelta,
Recirculation, scoring or promotion policy.

V0 supports CPU-accessible F16/F32 standard KV storage, transposed or ordinary
V, sequence ID 0 in an exclusively owned single-sequence cache. Shared/reused
layers or cells, pending shifts/copies, SWA wrappers, recurrent/other memory
families, quantized/device-only layouts and unsupported context types fail
closed. Capture uses model-layer IDs and resolves logical sequence/position;
restore resolves the current destination cell again. It supports compatible
contexts of the same live model, with matching resolved RoPE/context settings.
Native storage types, head dimensions and attention-cache rotations must match.
The snapshot format is private and is not a persistent cross-version format.

Exact restore uses native bytes, not diagnostic F32 conversion. Metadata heads
are KV heads, not query heads; cache-native K includes any already applied RoPE.
Attention-cache rotation block sizes in metadata are not RoPE angles. Restore
validates both components before writing, preserves unrelated data and cache
metadata, and does not update logits or recompute later rows. The caller owns
suffix consistency/replay. This is a point operation, not a general cache edit
transaction or a cache-wide copy facility.

Ordinary `test-kv-access` CTests cover F16/F32, ordinary/transposed V, GQA
metadata, different K/V dimensions, model-layer mapping, different physical
cells, sequence import, cross-layout restoration, snapshot ownership after
source-cache destruction, component isolation, invalid requests and incompatible
model/format rejection, and safe rejection of unallocated measurement caches. Existing cache/replay CTests remain required. A standalone
C++ client can include the installed extension header without private `src/`
headers; the local include/link check passed.

### Frozen functional diagnostic

The manifest `data/kv-functional-manifest.json` locks pairs 7->2 and 11->4,
cache model layers 6/12/16, alpha .03, beta 1, one pass and input-derived
anchors. Three development and three evaluation families each have retrieval,
update and other-object-update (distractor) variants: nine cases per split,
plus the required cross-task fixture control which is not evaluated. Evaluation
varies objects/locations and includes English and Swedish; language is confounded
with family and is not an independently estimated effect. These authored cases
are mechanism diagnostics, not a general reasoning benchmark. Function labels
come from input construction, not from interpreting model activations.

For each case/pair, capture baseline K/V at the end of the unique action span.
Replay the token once with the existing residual mix and retain Pass A logits.
Before decoding any suffix token, snapshot full treated KV and fork independent
trial contexts. For each cache layer, restore baseline K, baseline V, both, or
rewrite full treated K/V as the identity arm. All other treated KV remains.
The experiment checks the next logical position before and after every restore;
selected values must equal baseline and unselected values must equal treated KV.
Identity continuations must match full recirculation within 1e-4 per token.
No arbitrary raw-byte offsets are interpreted by the PoC.

This is a single-token A/readout/B experiment, not the four-token delayed-window
commit schedule used by the preceding transfer map. The first suffix prediction
uses Pass A logits. Later teacher-forced predictions use the selected KV state.
Restore occurs before those later writes, so no already-propagated suffix KV is
left behind. Full-state checkpoints isolate branches; generic point snapshots
only replace the selected K/V components.

Primary restoration effect is full-recirc margin minus restored-arm margin.
A positive value means the restore lowered the margin; a negative value means
it raised it. This is not automatically removal of a benefit: full recirculation
can itself be harmful. The optional signed fraction divides by the original
recirculation gain; absolute gain <= 1e-4 gives null. Negative outcomes and
undefined fractions remain in the report. Norm/cosine observations describe
cache-native changes and do not establish addressing/content function labels.
Restoring both at one layer need not recover baseline because other layers'
KV remains treated. No attention weights, Q tracing or full mediation claim is
included.

`kv-functional-analysis.py` checks case hashes, completeness, restoration timing,
arm sets and identity scores. It emits per-case CSV/JSON, per-operation summaries
and family-paired update-minus-retrieval and distractor-minus-retrieval effects.
The original recirculation gain is shared by the three layer records and is
counted only once per case/pair for operation contrasts. Pair timing is cumulative
within the three records; the report counts its final value once.

```sh
cmake --build build-merge --target llama-recirculation-poc test-kv-access test-kv-cache -j8
ctest --test-dir build-merge -R '^(test-kv-access|test-kv-cache|llama-agent-recirculation-.*-ctest)$' --output-on-failure
build-merge/bin/llama-recirculation-poc \
  --model /path/to/Qwen3-0.6B-Q8_0.gguf --experiment-mode kv-functional-trace \
  --eval-cases-file pocs/agent/recirculation/data/kv-functional-smoke.jsonl \
  --alpha 0.03 --beta 1 --trace /tmp/kv-functional-smoke.jsonl
```

The smoke is the first development triplet, not an independent evaluation.
For each full split, replace the smoke cases path with
`data/kv-functional-development.jsonl` or `data/kv-functional-evaluation.jsonl`.
Analyze a completed split with:

```sh
python3 pocs/agent/recirculation/kv-functional-analysis.py \
  /tmp/kv-functional-evaluation.jsonl \
  pocs/agent/recirculation/data/kv-functional-manifest.json \
  pocs/agent/recirculation/data/kv-functional-evaluation.jsonl \
  evaluation /tmp/kv-functional-report
```

Completed phases: documented generic contracts; ordinary CTests and cache
adapter; functional development smoke; frozen development and held-out runs;
reporting and source provenance. All eleven CTests passed. Final smokes (18 and
6 layer records) exited 0 and reproduced the initial smoke token scores exactly
(maximum difference 0). The external public-header C++ client also passed. No MCP, learned controller, promotion or new
selection heuristic is introduced.

### Qwen3 KV Functional Trace findings

Both frozen splits completed with clean exit code 0: 54 layer records each,
covering nine cases, two pairs and three cache layers. Every record includes
four restoration/identity arms. Development pair wall time was 9.06 minutes;
evaluation was 10.75 minutes. These include context creation, checkpointing and
continuation scoring, and are not production latency estimates. Native Qwen3
cache storage was F16, with 8 KV heads and 128 dimensions per head for both K/V.

| Pair | Input variant | Development mean gain | Evaluation mean | Evaluation median | Evaluation regressions |
| --- | --- | ---: | ---: | ---: | ---: |
| 7->2 | retrieval | -0.18540 | +0.07899 | +0.06354 | 1/3 |
| 7->2 | update | +0.03658 | -0.08389 | -0.09750 | 3/3 |
| 7->2 | distractor | -0.07495 | -0.01729 | -0.03137 | 2/3 |
| 11->4 | retrieval | -0.16064 | +0.09165 | +0.12043 | 0/3 |
| 11->4 | update | +0.21241 | -0.02096 | -0.01065 | 2/3 |
| 11->4 | distractor | -0.02307 | -0.02224 | +0.03614 | 1/3 |

Update-minus-retrieval was positive in all three development families for both
pairs (mean +0.22198 for 7->2, +0.37305 for 11->4), but negative in all three
evaluation families (mean -0.16288 and -0.11261). This does not support a stable
update-specific trigger. Language/family/template differences are confounded,
so the reversal cannot be assigned to language alone.

One conditional path observation: for 11->4 retrieval at cache layer 16,
restoring baseline K lowered margin in all three evaluation cases. The removed
margin effects were +0.16080, +0.01303 and +0.12646 (mean +0.10010). V restores
were mixed: +0.03082, +0.04162, -0.10233. This supports local sensitivity to the
changed K state in those treated contexts; it does not identify attention
addressing as the unique mechanism or establish a general retrieval circuit.
K, V and joint effects are non-additive and may exceed the original gain.
All case/arm outcomes, including negative effects and undefined ratios, remain
in the raw traces and per-case reports.

Artifacts: `results/kv-functional-qwen3/` contains separate development and
evaluation reports and CSVs. A final smoke verifies successful-run numerical
reproduction after facade output-staging and defensive offset-validation polish;
those changes do not tune any layer, input, dose or restoration arm. CTest verifies rejection of unallocated buffers; the final short model smoke
checks that successful inference remains unchanged after that guard. Full-run
and final binary hashes are retained separately for provenance. The snapshots
are ephemeral runtime objects; traces retain their observations and scores,
not persistent native snapshots.

## Frozen cross-layer transfer map

`--experiment-mode transfer-map` runs all sources 7/11/14 x destinations 2/4/6
at two input-derived anchors, with alpha 0.03, beta 1 and one replay round.
`update_end` is the final token overlapping the unique `update_text` span;
`answer` is the second-to-last token of the rendered prompt, matching the
historical answer-point definition. It is not the first generated answer token.
Tokenization must round-trip and continuation tokens must preserve the prompt.
The four-token replay window starts two tokens before the anchor at both
positions. Scoring uses the existing window A/readout/B contract:
the first prediction after the window uses Pass A logits, later predictions
use the selected KV state. No future answer information selects an anchor.

The frozen manifest `data/transfer-map-manifest.json` pins all 18 configurations,
four authored new cases and their SHA-256, control seed, observation layer and
analysis questions. Cases vary objects, old/new locations and two templates;
this is a small state-tracking mechanism study, not a broad reasoning benchmark.
There is no winner selection or retuning from this map.

Every cell uses direct norm-matched source addition, an alpha-zero exact
identity patch, and a fixed unrelated pseudorandom direction (seed 20261129)
normalized to the same injection norm. Identity continuations must match the
baseline within 1e-4 per token, identity patch norm must be zero, and actual
direct/control patch norms must agree within 1e-4. Results include relative
patch norm, raw full-vector downstream displacement at the same layer-input
16 and same treated token, branch log probabilities and total cell wall time.
Fresh contexts and checked sequence-state import preserve trial isolation.

`transfer-analysis.py TRACE MANIFEST CASES OUTPUT` requires every unique cell,
checks the frozen case hash, emits every case/configuration and computes
specific gain = direct gain - control gain. It reports median and regression
counts, paired destination differences (4-2, 6-2, 6-4), update-minus-answer
position differences, and source differences (11-7, 14-7, 14-11). These raw
paired observations are exploratory with four cases; no significance claim
or coordinate-system compatibility inference follows from a favorable cell.
The two SVG maps show both mean gain and mean specific gain.

Run from the repository root:

```sh
build-merge/bin/llama-recirculation-poc \
  --model /path/to/Qwen3-0.6B-Q8_0.gguf \
  --experiment-mode transfer-map \
  --eval-cases-file pocs/agent/recirculation/data/transfer-heldout.jsonl \
  --alpha 0.03 --beta 1 --trace /tmp/transfer-map-qwen3.jsonl
python3 pocs/agent/recirculation/transfer-analysis.py \
  /tmp/transfer-map-qwen3.jsonl \
  pocs/agent/recirculation/data/transfer-map-manifest.json \
  pocs/agent/recirculation/data/transfer-heldout.jsonl \
  /tmp/transfer-map-report
```

The source/destination defaults in the generic configuration event do not
replace this mode's fixed grid; the per-cell fields identify actual layers.
An initial run used a six-token window clipped at the prompt boundary, which
confounded position with replay length. It was aborted before outcome analysis
and replaced with the fixed four-token run. Only the replacement run is used
for this experiment; the correction does not select cases, layers or dose.

### Qwen3 transfer-map result

The corrected 72-cell run completed with exit code 0. All identity, injection
norm, replay-horizon, fixed-observation-layer and baseline-consistency checks
passed. Summed cell wall time was 16.44 minutes on single-thread CPU, including
context creation and all control/scoring arms; this excludes compilation and
the aborted window-contract attempt. This is experiment cost, not a production
recirculation latency estimate.

| Source | Destination | Anchor | Mean gain | Median | Regressions | Mean specific gain |
| ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 7 | 2 | update_end | -0.04022 | -0.01275 | 2/4 | +0.00557 |
| 7 | 2 | answer | -0.04713 | +0.00265 | 2/4 | -0.04236 |
| 7 | 4 | update_end | +0.00984 | -0.00753 | 2/4 | +0.09016 |
| 7 | 4 | answer | -0.03342 | -0.03323 | 3/4 | -0.02750 |
| 7 | 6 | update_end | -0.15450 | -0.09318 | 4/4 | -0.12146 |
| 7 | 6 | answer | -0.05218 | -0.06909 | 3/4 | -0.05526 |
| 11 | 2 | update_end | -0.01593 | +0.01164 | 2/4 | +0.02985 |
| 11 | 2 | answer | -0.12395 | -0.09895 | 3/4 | -0.11917 |
| 11 | 4 | update_end | -0.05714 | -0.05299 | 4/4 | +0.02319 |
| 11 | 4 | answer | +0.05931 | +0.03302 | 2/4 | +0.06523 |
| 11 | 6 | update_end | -0.12838 | -0.16054 | 3/4 | -0.09534 |
| 11 | 6 | answer | -0.13102 | -0.13832 | 3/4 | -0.13410 |
| 14 | 2 | update_end | +0.00075 | -0.03778 | 3/4 | +0.04653 |
| 14 | 2 | answer | -0.03538 | -0.02340 | 3/4 | -0.03060 |
| 14 | 4 | update_end | -0.09019 | -0.07236 | 3/4 | -0.00986 |
| 14 | 4 | answer | -0.03283 | -0.04288 | 2/4 | -0.02692 |
| 14 | 6 | update_end | -0.12109 | -0.11714 | 4/4 | -0.08805 |
| 14 | 6 | answer | -0.08654 | -0.08844 | 3/4 | -0.08962 |

No configuration improved all four cases. Source 14 did not recover at either
destination 4 or 6: their means were negative at both anchors. Destination 6
had negative mean gains for all sources and anchors in these cases. A positive
mean for 14 -> 2 at update_end (+0.00075) hid three regressions and a negative
median. The positive 7 -> 4 update_end mean also had a negative median.

A predeclared destination contrast illustrates interaction: for source 11 at
the answer anchor, destination 4 beat destination 2 by +0.18326 on average
(3/4 cases); at update_end, the same contrast was -0.04121 (positive in 1/4).
The 11 -> 4 answer arm itself had mean gain +0.05931, median +0.03302 and
2/4 regressions; its mean advantage over the disturbance control was +0.06523.
This is a configuration/position-dependent result on four tasks, not proof of
coordinate-system compatibility or a reusable online policy. All configurations
remain reported; no winner was selected or promoted.

Artifacts in `results/transfer-map-qwen3/`: full trace, frozen manifest, tested
source hashes, `report.json` (including paired contrasts and interactions),
`per-case.csv`, `update_end.svg` and `answer.svg`. The initial aborted trace is
retained only under `/tmp/transfer-map-qwen3-aborted-six-token.jsonl`.

## Causal localization (initial development map)

`--experiment-mode causal-localization` accepts ordered reference/contrast pairs
and a trailing cross-task fixture control. It runs exact same-layer residual
replacement at layer inputs 2, 7, 14, at the update anchor, six tokens before
that anchor, and the second-to-last prompt token. The first position is a fixed
pre-update control, not a verified semantic old-state anchor. Pairs must have
equal token counts and aligned update positions. Each trial uses a fresh context;
self replacement must reproduce the contrast margin within 1e-4. Reference
and contrast are scored against the reference continuation alternatives.

This is ordinary activation patching with patched logits used immediately;
it differs from the A/readout/B contract used by recirculation. The JSONL rows
record margins, restoration gain, branch token log probabilities, CPU wall time
and self-replacement checks. Full reference replacement is an oracle diagnostic,
not a usable online intervention. Existing FlyDelta `causal_diagnostic` jobs
and scoped manifests already provide the host integration seam; this PoC mode
is a local experiment client and is not a new registered MCP tool.

Example: `--experiment-mode causal-localization --eval-cases-file
pocs/agent/recirculation/data/causal-development.jsonl`, with the existing model
and trace flags. This initial map is development-only. Transfer selection,
held-out evaluation, donor controls and heatmaps remain separate requirements
before claiming localization-guided recirculation gains.

Initial Qwen3 0.6B Q8_0 results: development localization completed 18
interventions (2 matched pairs, 3 layers, 3 positions), with self-replacement
checks passing. Mean restoration gain across positions/pairs was -0.00119 at
layer 2, +0.02075 at layer 7, and +0.08689 at layer 14. The predeclared rule
selected source 14, destination 2, alpha 0.03 before the two new evaluation
objects were run. Transfer was tested at the second-to-last prompt token;
the selected source does not imply that the localization position was optimal.

| Transfer source -> destination | Case 0 margin change | Case 1 | Mean |
| --- | ---: | ---: | ---: |
| Selected 14 -> 2 | -0.02529 | -0.05348 | -0.03939 |
| Reference 7 -> 2 | +0.04279 | +0.16322 | +0.10300 |
| Predetermined control 11 -> 2 | -0.06377 | +0.08360 | +0.00991 |

All arms used alpha 0.03 and beta 1, with matching actual injection norms.
All three processes completed successfully; source 11 was rerun to verify a
clean exit after the original process session became unavailable. Eight CTests
passed. The causal map did not identify a better transfer source in this small
probe. Same-layer oracle replacement and cross-layer self feedback remain
different interventions. No useful general trigger or causal circuit is established.

`results/causal-localization-qwen3/` retains the development trace, locked
selection, transfer summary, and three SVG charts. `causal-map.py` locks the
selection and renders the development map. `causal-report.py` summarizes the
three `/tmp/causal-transfer-{source}.jsonl` traces, verifies matching norms and
unchanged lag-one probabilities, and exports transfer/propagation charts.
The propagation chart separates expected and incorrect branches and only
covers the one treated prompt position, not a position sweep.

Remaining work before the full proposed study: exact semantic old-state anchors
instead of the fixed pre-update offset, same-site donor and shuffled-delta
controls, a position-aware source/destination search, larger independent holdout,
and a registered MCP facade over the existing FlyDelta diagnostic service.
The current deliverable is an executable development localization experiment
plus a locked, two-case transfer check; it does not yet expose a new MCP tool.

Method references: [Racing Thoughts](https://aclanthology.org/2025.naacl-long.155/),
[ROME causal tracing](https://rome.baulab.info/),
[activation-patching methodology](https://proceedings.iclr.cc/paper_files/paper/2024/hash/06a52a54c8ee03cd86771136bc91eb1f-Abstract-Conference.html).

## Representation availability diagnostic

`availability.py generate cases.jsonl` produces 16 training, 8 calibration,
and 8 test object-location cases, plus a required cross-task fixture control.
Current location (box/bag), previous location, and change/no-change are balanced.
Objects and sentence templates differ between splits. Locations remain shared:
this tests two-label decoding across objects and formulations, not unseen locations.

Run the PoC with `--experiment-mode availability --eval-cases-file cases.jsonl`
and the existing model/source/destination/alpha/beta/trace flags. Exported rows
contain frozen, unpatched layer-input vectors at the second-to-last prompt token
and at the beginning of the update sentence (before the new location), plus
one-round scalar recirculation answer-margin gain. The fixture control is skipped.
The intervention remains at the second-to-last prompt token.

`python3 availability.py analyze trace.jsonl` fits one L2-regularized linear
logistic probe per site/layer with identical fixed optimization (200 iterations,
step 0.5, penalty 0.01) and per-vector L2 normalization. Only training rows fit
weights. Calibration rows are reported without tuning. Raw correct-label score
gaps are correlated with margin gains on test rows; scores are not calibrated
probabilities, and separate probe scales can affect gap comparisons.
Decodability and correlation do not demonstrate causal use of information.
This initial diagnostic captures one shallow/deep pair (2/7), not a layer sweep.

The initial Qwen3 0.6B Q8_0 run (source 7, destination 2, alpha 0.03,
beta 1) exported all 32 cases and exited 0. Seven CTests passed. At the
answer-point capture, both layer probes classified 5/8 test cases correctly
(62.5%). Calibration accuracy was 62.5% shallow and 50% deep. The pre-location
control produced zero scores (8/8 ties in calibration and test), reported as
50% tie-adjusted accuracy. No information about the future location was decoded
there. The test score-gap/margin-gain Pearson correlation was 0.1243.
Recirculation increased mean test margin by +0.02572 (median +0.02609), with
5 improvements and 3 regressions. These eight balanced but closely related
cases do not show a deep-layer decoding advantage or a useful gap-based trigger.
Low probe accuracy also limits any conclusion about information absence.
Artifacts: `/tmp/availability-cases.jsonl`, `/tmp/availability-qwen3.jsonl`,
`/tmp/availability-qwen3.log`, `/tmp/availability-report.json`.

## Group selection diagnostic (current selective-mask mode)

The current `selective-mask` mode uses four disjoint equal-size coordinate
groups from a deterministic shuffled partition (seed 41). All methods choose
from these same groups. Magnitude ranks total absolute source activations;
sensitivity ranks mean full-source-layer displacement divided by actual
injection norm; outcome ranks mean answer-margin gain. All rankings use only
object-location development cases, and are locked before evaluation.

The trace selection event records all three score arrays and `method_groups`
in magnitude/sensitivity/outcome order. In each case event, `selected_mask`
is the outcome-selected group. `random_controls[0:3]` are the independent
seed-101/103/107 controls, and entries 3, 4, 5 are the magnitude, sensitivity,
and outcome arms. Duplicate choices are valid. Every masked arm is explicitly
checked against the scalar injection norm. Each arm reports separate expected
and incorrect continuation log probabilities and total replay time.

This is a diagnostic on reused authored fixtures. It does not provide a fresh
independent generalization test. The prior single-case mask experiment below
is retained as historical evidence; its candidate set has been superseded.

Qwen3 0.6B Q8_0 diagnostic run (source 7, destination 2, alpha 0.03,
beta 1; evaluation object cases 1, 2, 3) exited 0. Magnitude selected group 1;
sensitivity and outcome both selected group 2. Mean development margin gains
for groups 0-3 were -0.02237, +0.02624, +0.04483, -0.04039.

| Arm | Mean evaluation margin change | Median | Improved cases |
| --- | ---: | ---: | ---: |
| Scalar | -0.00378 | -0.03962 | 1/3 |
| Magnitude | -0.10936 | -0.05406 | 0/3 |
| Sensitivity / outcome | +0.03121 | -0.00103 | 1/3 |
| Random seed 101 | -0.05429 | -0.05363 | 0/3 |
| Random seed 103 | +0.00593 | +0.01754 | 2/3 |
| Random seed 107 | +0.05945 | +0.11293 | 2/3 |

Sensitivity and outcome coincide here, so their efficacy cannot be distinguished.
Their positive mean comes from one improvement against two regressions. A random
control has a larger positive mean, so this run does not establish superiority
of the selection rule. All norm checks and six model-free CTests passed.
Raw trace: `/tmp/recirculation-groups-qwen3.jsonl`; process log:
`/tmp/recirculation-groups-qwen3.log` (temporary local artifacts).

## Component-selective source feedback experiment

`--experiment-mode selective-mask` compares the scalar source patch with one
fixed, 25%-density coordinate mask and three independent random masks. The
selected source components are renormalized to the ordinary injection norm.
All arms use the same alpha, layer pair, target position, one extra replay
pass, and frozen model. This tests this PoC's same-token A/rewind/B replay,
not the paper's cross-token recurrence or trained adaptive vector gates.

The development-only candidates are a top-source-magnitude mask and three
deterministic random masks (seeds 11, 23, 37). The highest mean development
answer-margin change selects the fixed mask before held-out evaluation.
Independent random controls use seeds 101, 103, 107. Selection and evaluation
currently use `object_location` cases only. The trace includes selected
indices, development scores, case margins, expected and incorrect token log
probabilities, actual patch norms, and replay time. The first continuation
prediction uses the Pass A logits in all arms.

```sh
build-merge/bin/llama-recirculation-poc \
  --model /path/to/qwen3-0.6b-q8_0.gguf \
  --experiment-mode selective-mask \
  --dev-cases-file pocs/agent/recirculation/data/development-v2.jsonl \
  --eval-cases-file pocs/agent/recirculation/data/evaluation-v2.jsonl \
  --case-id v2-evaluation-object-0 \
  --source 7 --destination 2 --alpha 0.03 --beta 1 \
  --trace selective-mask.jsonl
```

This is a mechanism probe on small templated cases. The selected mask can
overfit development data; no held-out gain, semantic meaning of individual
coordinates, online selection policy, or FlyDelta promotion is assumed.

An elevated Qwen3 0.6B Q8_0 CPU smoke on `v2-evaluation-object-0` completed
with exit code 0. Development selected the source-magnitude mask (mean
development margin change +0.0167). On the single held-out case, margins were
-0.1463 without intervention, -0.4474 for scalar feedback, -0.5011 for the
selected mask, and -0.6295/-0.3519/-0.5629 for the three random controls.
The patch displacement norms agreed at 0.35559 within tolerance. The selected
mask did not help this case; this smoke verifies execution, not efficacy.

## Experimental alternative direction

`--experiment-mode alternative-direction` is an offline comparison. It fits one
unit direction from `object_location` development cases only. For each case it
replaces the new location in the `UPDATE` sentence with the known old location,
requires equal token counts, and captures the destination layer input at the
second-to-last prompt token in both versions. It averages normalized
updated-minus-counterfactual differences. The expected/incorrect answer labels
are used only to construct these development counterfactuals and to score the
separate evaluation cases. Training IDs, exclusions, capture site and semantic
role are recorded in the trace. This is an experimental direction, not a
FlyDelta concept candidate or verified repair direction; it bypasses no
FlyDelta evidence or promotion gate.

The fit now records leave-one-out alignment for each development case: it
builds the direction from the other development contrasts and compares that
direction with the excluded contrast. The same check is made at the source
layer, which is later than the destination layer and supplies a separate
development-only reference. Undefined mean or cosine is recorded as JSON
`null`; token-count exclusions remain explicit in the fit trace.

For every intervention round, the PoC measures the change in source-layer
input at the patched token and projects it onto the unit source-layer
reference. This downstream projection uses no held-out answer or
counterfactual. It is reported for baseline-direction, alternative,
permuted and norm-matched arms without changing any patch or commit decision.
An increased projection shows that the reference feature became more present
at that capture site; it is not proof of a better answer or of a distinct
internal hypothesis.

The evaluator also reports post-hoc alignment with each held-out
updated-minus-counterfactual capture when token counts match. Held-out labels
are used for this diagnostic only, after the development direction is fixed;
alignment never selects an arm or changes its patch.

The evaluator replays the same final six prompt tokens and intervenes at the
second-to-last position in every arm. It reports baseline, ordinary
recirculation with one and two rounds, alternative direction with one round,
alternative direction followed by a recirculation update, a fixed alternative
patch replayed for two rounds, and a cyclically permuted direction control.
It also replays a two-round fixed-direction control whose first patch is
identical to the alternative arm and whose second patch has the same norm as
the alternative-plus-recirculation arm. This isolates direction change from
second-round dose change within a declared numerical tolerance.
Each initial injected displacement has norm `alpha * ||destination||`; the
two-round arms share the same replay budget. The fixed-patch arm tests whether
source feedback adds anything beyond repeating the same intervention. The
permutation is a geometry-preserving control, not a second semantic concept.
All arms use teacher-forced expected and incorrect continuations and record
both token log-probability paths, patch norms, replay wall time and entropy decisions. The
reported margin is `expected total - incorrect total`; no arm is selected
online by the answer label.

```sh
<build>/bin/llama-recirculation-poc \
  --model /path/to/Qwen3-0.6B-Q8_0.gguf \
  --source 7 --destination 2 --alpha 0.03 \
  --experiment-mode alternative-direction \
  --dev-cases-file pocs/agent/recirculation/data/development-v2.jsonl \
  --eval-cases-file pocs/agent/recirculation/data/evaluation-v2.jsonl \
  --case-id v2-evaluation-object-0 --trace alternative-direction.jsonl
```

Repeat `--case-id` for `v2-evaluation-object-0` through
`v2-evaluation-object-7` to run the fixed eight-case object comparison.

Predeclare case IDs and all parameters before a held-out run. The current v2
data use repeated templates, so separation by ID is weaker than an independent
task distribution. The counterfactual can also encode lexical differences
between locations. A result on these cases would establish neither a general
alternative-reasoning ability nor a valid online commit rule. The evaluator
does not change resident inference, the frozen model, or FlyDelta activation.

In a 2026-11-28 Qwen3 0.6B Q8_0 CPU run with layers `7 -> 2` and alpha `0.03`,
all eight development object contrasts had equal token counts. On eight
separate v2 evaluation object cases, mean margin changes against baseline
were +0.0327 for ordinary one-round recirculation, -0.0098 for ordinary
two-round, -0.0641 for alternative one-round, and -0.0457 for alternative
followed by recirculation. The latter improved four cases and worsened four.
Replaying the same alternative patch for a second round matched its one-round
margin, as expected for a deterministic fixed patch. The permuted-direction
control had mean -0.0050. Held-out contrast alignment was unavailable for
three cases with unequal counterfactual token counts; the five defined
cosines were 0.1503, 0.2000, 0.0645, -0.1206 and 0.0111. These observations
do not support this particular direction as a reliable alternative-state
intervention. They do not rule out better grounded concept directions.
The final matched-second-round control had mean margin change -0.0391; the
alternative-plus-recirculation arm was -0.0066 below that control on average,
with mixed per-case signs. The development contrast alignment ranged from
0.270 to 0.478, higher than the defined held-out alignments. This supports a
weak-transfer interpretation for this particular extraction rule, not a
conclusion about FlyDelta concept directions generally.

The Qwen2.5 1.5B Q4_K_M exploratory run used layers `14 -> 4` and the same
alpha. Its trace contains all eight development fits and all eight evaluation
case results. Alternative-plus-recirculation changed the margin by -0.4517 on
average, with one improvement and seven regressions. The ordinary two-round
arm changed it by -0.4676. The run printed its `PASS` case count, but its
shell process was interrupted after that output and returned 130; treat these
as complete case observations without a clean process-exit proof. It preceded
the matched-second-round control, so no Qwen2 result is reported for that arm.

The follow-up diagnostic smoke on 2026-11-28 kept Qwen3 layers `7 -> 2` and
alpha `0.03` fixed. All eight development contrasts were retained. Median
leave-one-out alignment was -0.0371 at the destination layer and +0.1999 at
the downstream source layer. On `v2-evaluation-object-0`, one-round ordinary
recirculation changed downstream projection by +0.0158 and answer margin
from -0.1463 to -0.4474. The alternative patch changed projection by +0.0472
but margin to -0.5297. Baseline has no patch projection. These are one-case
mechanism observations: greater projection toward the development reference
did not predict a better answer. The earlier eight-case answer-margin results
above were not rerun with this new diagnostic because it cannot change the
intervention or scoring path.

## Historical UPDATE-case regression

`--experiment-mode historical-window` replays a six-token prompt window around
the known `UPDATE` position from the original evaluation fixtures. It compares
the original targeted single-token arm with a forced window replay and the
window's predeclared entropy-based commit policy. The known position is an
offline diagnostic oracle. The expected and incorrect answer strings are used
only to score teacher-forced continuations, never to select the window or
commit a trial. The first continuation token uses Pass A logits in both window
arms; subsequent tokens use the respective exported KV state. Baseline parity
with the original scorer is reported for every case.

### Feedback geometry experiment

The historical-window trace now also reports the patch displacement norm for
each round, cosine between successive displacement vectors relative to the
original destination input, and the successive norm ratio. A zero displacement
has undefined cosine or ratio and is written as JSON `null`. The trace gives
token log probabilities for the expected and incorrect teacher-forced
continuations in the baseline, refined, and matched-dose arms, plus per-token
refined-minus-baseline deltas. The branches remain separate even when their
tokens or lengths differ.

The matched-dose arm reruns one round with alpha chosen so that its injected
patch displacement norm matches the final patch of the requested multi-round
run. When the final and first-round norms already agree within the declared
1e-4 times max(1, first-round norm), it keeps the original alpha to avoid a
numerically different run for a negligible dose change. The trace reports the
achieved relative norm error. This matches the injected layer-input
displacement, not CPU work, later KV changes, or behavioral effect.
It is a control for dose magnitude, not an alternate online policy. The
existing entropy commit decision is recorded but does not select the reported
forced or matched outcomes.

Predeclare the model, pair, alpha, window and case IDs before running. Use one
round as the replay parity control, then two rounds and its norm-matched
one-round control. Keep the three historical cases as mechanism probes. For a
quality comparison, select any analysis rule using development cases and run
the fixed rule once on separate held-out cases. The existing v2 fixtures
remain templated and need broader independent tasks for a general claim.
Report every case, including regressions, no-trigger results, undefined
geometry, both token paths, total answer margin, and replay wall time. A
distinct direction at comparable norm and a favorable held-out margin would support further investigation; it
would not by itself establish better reasoning or justify changing the commit
rule. No new layer choice, dose policy or FlyDelta promotion is part of this
experiment.

An initial Qwen3 0.6B Q8_0 mechanism run on the three historical cases used
two rounds with layers `7 -> 2` and alpha `0.03`. The successive patch
direction cosines were 0.999911, 0.999921 and 0.999952; norm ratios were
0.999911, 0.999921 and 0.999953. The matched one-round arm retained alpha
`0.03`, with relative patch-norm errors below 0.00009. Its margin gains were
+0.0456, +0.2222 and +0.0751, compared with two-round gains of -0.1694,
+0.2905 and -0.0053. Thus a nearly unchanged patch direction and magnitude
did not imply a nearly unchanged answer margin in these cases. This is a
three-case diagnostic, not evidence that iteration generally helps. The trace
contains both continuation branches and their per-token effects.

```sh
<build>/bin/llama-recirculation-poc \
  --model /path/to/Qwen3-0.6B-Q8_0.gguf \
  --source 7 --destination 2 --alpha 0.03 \
  --experiment-mode historical-window \
  --eval-cases-file pocs/agent/recirculation/data/evaluation.jsonl \
  --case-id eval-object-1 --case-id eval-object-2 \
  --case-id eval-relation-1 --window-rounds 2 \
  --trace historical-window.jsonl
```

This mode is a regression probe for previously positive targeted-margin cases,
not a new held-out evaluation. Do not tune its pair, dose, window or commit
rule on these cases and then claim an independent improvement. A positive
margin change means the expected continuation became relatively more likely;
it does not imply that the model preferred the expected answer.

On 2026-11-28, the current Qwen3 0.6B Q8_0 build produced these margin changes
relative to its own baseline at two rounds (`alpha=0.03`, layers `7 -> 2`):

| Case | Original targeted | Forced window | Entropy policy | Committed |
| --- | ---: | ---: | ---: | :---: |
| `eval-object-1` | +0.0456 | -0.1694 | -0.1694 | yes |
| `eval-object-2` | +0.2222 | +0.2905 | 0 | no |
| `eval-relation-1` | +0.0751 | -0.0053 | 0 | no |

The baseline parity delta was zero for all three cases. None changed the
preferred answer. The entropy rule accepted the harmful window in the first
case and rejected the beneficial forced window in the second, so this test does
not support entropy reduction as an answer-quality commit rule. The earlier
archived targeted gains were +0.2170, +0.2536 and +0.2260 respectively; a
current-build recomputation retains their positive signs but differs in size.
The archived run used an earlier, partly uncommitted PoC snapshot. Consequently
the old and current numbers must not be treated as exact numerical replicas.
As a mechanism control, a one-round forced window gave exactly the same gains
as the current targeted arm for all three cases (+0.0456, +0.2222, +0.0751),
while the entropy rule rejected all three. Thus the two-round differences are
caused by the additional refinement rather than the six-token replay or the
continuation scorer. The eight selected recirculation and FlyDelta CTests
passed, including the new historical-window bounds contract.

## Experimental window refinement (in progress)

`window.h` tests a separate, bounded mechanism: save a full prefix context,
decode six fixed tokens, restore the prefix into a fresh trial context, and
replay those tokens with a replacement at one layer-input position. Round one
uses the same norm-matched patch as targeted recirculation. Later rounds use
the source-layer input captured during the previous patched replay:

`z_next = (1 - 0.5) * z_prev + 0.5 * (d_A + alpha * normmatch(s_prev, d_A))`.

Each round starts from the identical prefix. Only the last trial state is
eligible for continuation. The trial is selected when normalized next-token
entropy drops by at least 0.001 against the unpatched window. This is an
internal confidence proxy, not evidence that the answer is correct. The
mechanism rejects zero-norm or non-finite captures, overlarge patches, a
target without two earlier and one later window token, and more than three
rounds. Uncertainty rise and normalized activation-difference curvature can
select the first eligible target; a no-trigger result keeps baseline state.

Run the current functional mechanism check with a CPU Qwen model:

```sh
<build>/bin/llama-recirculation-poc --model MODEL.gguf \
  --source 7 --destination 2 --alpha 0.1 \
  --experiment-mode window-smoke --trace window-smoke.jsonl
```

The smoke checks identity replay, one-round equivalence with targeted replay,
one- through three-round source feedback, no-trigger handling, context-state
restore, and one continuation token. This path is a teacher-forced mechanism
check. The separate resident smoke below tests the active agent transport.
The experimental FlyDelta recall below is available through a resident opt-in;
do not interpret this teacher-forced smoke as evidence for active-agent benefit.

The smoke also exports the refined trial sequence through
`llama_state_seq_get_data`, imports it into a larger fresh context with
`llama_state_seq_set_data`, and compares the next decoded logits with a direct
refined continuation. It repeats the comparison after one more token. This
probes the state-transfer seam needed by a resident slot;
it does not yet prove transfer into a live multi-slot server context.

An opt-in agent generation request now carries `common_agent_recirculation_request`
through the resident server task. It is accepted only for an isolated CPU
completion with one slot, no speculative decoder, no streaming, no prompt
cache, and a Qwen2/Qwen3/Phi3 model. After six generated tokens have been
decoded, the server replays the fixed window in separate contexts, compares
the unpatched trial logits against the live logits, and imports the chosen
sequence KV only when the predeclared entropy rule accepts the trial. The
immediately sampled token still uses the original logits; imported KV can
affect later tokens. The final response carries attempt, target, rounds,
entropies, commit, and failure reason. This is experimental transport data,
not a FlyDelta `HELPED` result or an automatic activation.

The resident smoke exercises that request/result path:

```sh
<build>/bin/llama-recirculation-resident-smoke MODEL.gguf
```

The smoke checks execution and transport, not answer quality. A separate
locked development/holdout comparison is still needed before using the
internal entropy rule as an effective policy.

Resident CPU checks on 2026-11-28 used Qwen3 0.6B Q8_0 and Qwen2.5 1.5B
Q4_K_M. Both completed 20 generated tokens with two replay rounds and returned
the typed observation. The default number-list prompt did not pass the
0.001 entropy-gain commit rule on either model. For Qwen3 with alpha=0.2 and
the prompt `What might be inside an unopened box?`, entropy fell from
0.02198 to 0.02019 and the refined sequence was imported into the live KV.
The 20-token completion matched the baseline text. This verifies execution
and state selection, not an answer-quality benefit. During integration, the
Qwen2 Q4 trial baseline initially differed from live generation when the
trial prefixed one token at a time. Matching the resident batch-prefill and
context settings resolved the mismatch; the live/trial logit comparison
remains a required guard before import.

## Experimental FlyDelta recall

The resident host can wrap its normal inference adapter with a scope-bound
recirculation memory. The opt-in host configuration requires an existing
FlyDelta lifecycle journal and an exact model-profile fingerprint. A request
must also set `recirculation_experiment_mode`, `scope`, and a host-selected
`recirculation_context_key`. After a committed replay, the host appends an
`observed` `flydelta_experiment` record containing the layer pair, dose,
window size, target mode, rounds and entropy observation. This is not a
candidate, an active adapter, or a `HELPED` outcome.
The same host opt-in fields are available through normal
`common_agent_inference_options`. They participate in the resident model
reuse key, so switching journal or fingerprint rebuilds the host instead of
reusing stale inference state. No daemon or CLI flag enables this by default.

On a later request with the same namespace, project, model profile and context
key, the host retrieves the newest matching profile and injects
the typed recirculation request before generation. A different identity or
ordinary generation cannot recall it. The resident smoke exercises the
complete remember/recall path when the first run commits. A context key is
supplied by the experimental host; the model does not infer one from its own
answer. This mechanism is for scoped experimentation. It does not establish
that a lower-entropy replay improves task outcomes.
The default scope is one session; an explicit project memory scope permits
reuse across sessions in that project. Turn and global scope are rejected.
The model-free CTest covers in-memory isolation and reopening the existing
JSONL lifecycle journal before recall.
If a recalled profile completes its rounds but no longer meets the same
entropy-gain rule, an append-only suppression record prevents further recall
for that context. An explicitly tested different configuration can supersede
the suppression. Technical replay failures do not suppress a profile.

The 2026-11-28 resident Qwen3 smoke with the unopened-box prompt confirmed
`committed=1` on the explicit run and `recalled=1` on the next generation in
the same session/context. The default Qwen2 smoke reported `committed=0` and
`recalled=0`. Both are transport and policy observations; neither measures a
verified improvement in answer quality.

On 2026-11-28, the model-free recirculation CTests passed 5/5. CPU smokes passed
for Qwen2.5 1.5B Q4_K_M and Qwen3 0.6B Q8_0. Both showed zero maximum logit
error for identity replay and one-round targeted equivalence. Later-round
patch changes were nonzero. On the single Qwen3 smoke window, normalized
next-token entropy changed from 0.09727 to 0.09880, 0.09564 and 0.09950 for
one, two and three rounds respectively. For Qwen2.5 it changed from 0.25056
to 0.23616, 0.23767 and 0.24439. These are confidence-proxy observations
on one fixed token window per model, not answer-quality evidence.

## Targeted token trigger experiment

`--experiment-mode target-evaluate` compares four one-intervention policies on the
same held-out cases and the configuration in an existing locked selection file:
the known update position (diagnostic oracle), the final token of a host window,
the first online activation-novelty threshold crossing, and a deterministic
random position in the same window. The window is the four-token suffix ending
at the update position. It is derived from the input's `update_text` span and
does not inspect either answer. The host-window arm can coincide with the oracle
on these fixtures; their equal results are an expected control, not independent
evidence of position discovery. The random position uses a stable hash of the
case ID. Novelty uses cosine distance between consecutive destination layer
inputs captured in Pass A. Its first window token has no previous window capture
and cannot trigger. Zero-norm vectors do not trigger. A threshold crossing
commits at most one A/rewind/B replay. A no-trigger sequence keeps Pass A's KV.

For example, after a locked development selection exists:

```sh
<build>/bin/llama-recirculation-poc --model MODEL.gguf \
  --experiment-mode target-evaluate \
  --eval-cases-file pocs/agent/recirculation/data/evaluation-v2.jsonl \
  --selection-file LOCKED_SELECTION.json --novelty-threshold 0.15 \
  --trace target-evaluation.jsonl
```

The default threshold of 0.15 is exploratory, not calibrated. Fix a threshold
using development material before treating held-out results as a comparison.
`target_evaluation` rows retain no-trigger cases, selected position, margin
change, per-arm time, and log-probability deltas from the selected token onward
for both answer paths. Lag 1 uses Pass A logits and should be unchanged when
the earlier KV prefix is identical.
This tests token targeting only. It does not learn a trigger or alter model
weights, layer-pair selection, dose selection, or production inference.

Recirculation returns a normalized deep-layer representation to a shallower layer, allowing information from one token to affect subsequent tokens through the KV cache. This opt-in experiment uses frozen weights, CPU inference, one sequence and at most one extra pass per token. It can replay every token or only a selected position. The production agent does not automatically invoke this PoC.

## Dependency contract

Let `H(t)` be the committed KV prefix containing only positions below `t`.
The operation is serial, including prefill:

| Phase at input position `t` | Reads | Produces | Retained output |
| --- | --- | --- | --- |
| A | token `t`, confirmed history from B positions `<t` | provisional KV at `t`, `d(t)`, `s(t)`, logits A(t) | copied captures and A(t) |
| Rewind | synchronized provisional KV at `t` | history from B positions `<t` | provisional current KV removed |
| B | same token and position, same prefix, replacement at `d` | patched KV at `t`, logits B(t) | patched KV only |
| Next input `t+1` | token `t+1`, history including B's KV at `t` | next A logits and captures | A logits read out once |

Replacement is `beta*d + alpha*(norm(d)/norm(s))*s`. Defaults: alpha=0.1,
beta=1, one extra pass. Beta=0.9 is an explicit alternative experiment.
Source and destination are zero-based layer-input boundaries; boundary N>0
corresponds to the output of block N-1 and boundary 0 is the embedding input.
Capture is pre-patch. The Qwen2, Qwen3 and Phi3 patches are before attention and FFN.

[Recirculation v3, section 2 and Figure 3](https://arxiv.org/html/2608.17981v3#S2)
defines `z[t+1,t,d] = alpha*f(z[t,t,s]|d,t) + beta*z[t,t,d]`, with the source
rescaled to the destination L2 norm and `beta=1` by default. Its recurrence
crosses both depth and token step: the second stack for token `t` supplies the
history used by token `t+1`, and readout is from the first stack. The A / rewind
/ B sequence above has those dependencies for three successive tokens:
`A0 -> B0 KV -> A1 -> B1 KV -> A2 -> B2 KV`, while readout is `A0, A1, A2`.
This matches the paper's one-extra-iteration serial dependency schedule. The
implementation does not reproduce the paper's model setup, data, layer sweep or
adaptive policy, and does not claim its reported results.

The available [minimal PyTorch gist](https://gist.github.com/huskydoge/1ff29693e2172226ec26081f208b19d6)
describes itself as an unaffiliated serial reference, not the authors' serving
implementation. Its one-position rewind, same-token second pass, retained B
cache and first-pass readout match the dependency sequence above. It corroborates
the schedule but is not authoritative. No author-maintained executable reference
was identified. The gist uses block outputs; this PoC captures zero-based block
inputs, so the boundary immediately before block `d` corresponds to output of
block `d-1`.

The `targeted_same_token_replay` arm uses ordinary inference before and after one
identified token and runs A / rewind / B only at that position. This isolates a
critical-token deep-to-shallow transfer described as related work in the paper;
it is not the paper's every-token recurrence. A norm-matched donor control takes
a source vector from another preselected case and rescales it to the target
case's source norm without reading the donor's expected answer.

The FlyDelta two-pass helper runs independent generations and is not used.
No FlyDelta learning, activation, or promotion is connected to this experiment.

## Interfaces and failure handling

`runner.h` orchestrates a contiguous sequence through a small backend interface.
`llama-backend.h` exclusively owns a fresh CPU context with one sequence, one
thread, ordinary causal attention, and no offload or context shifting. Config
is copied and immutable. It rejects models other than Qwen2, Qwen3 and Phi3 or unsupported memory
before the first decode. The runner does not access concrete cache cells.

The experimental functions in `llama-ext.h` query replay support, validate the
current last position, and remove that position. Memory implementations reject
support by default. Standard KV accepts only a single exclusive sequence,
without SWA, cell sharing, queued copies or pending shifts. `pos + 1` overflow
and wrong/missing last positions are rejected. These operations require
exclusive context ownership and synchronized decode. They are not a general
transaction, do not restore sampling/output state, and do not undo earlier
context shifting. This runner never shifts or imports a prompt cache.

Capture and logits are copied before B. `applied` continues to mean row match
while preparing graph input; success additionally requires completed B and
committed state. Hooks are cleared on every exit. Decode failure, exceptions,
invalid captures or failed rewind discard the context; further steps fail.
A discarded context cannot be reused. Disabled execution runs one ordinary
pass without capture or patch and returns its logits.

## Build and contracts

Configure with `LLAMA_AGENT_BUILD_POCS=ON`, `LLAMA_RECIRCULATION_POC=ON` and
`BUILD_TESTING=ON`. Recirculation is off by default. Build:

```sh
cmake --build <build> --target llama-recirculation-poc test-agent-recirculation-contract test-agent-recirculation-runner test-agent-recirculation-memory test-agent-recirculation-window test-agent-recirculation-historical-window -j8
ctest --test-dir <build> -R '^llama-agent-recirculation-(contract|runner|memory|window|historical-window|analysis)-ctest$' --output-on-failure
```

Assertions remain enabled in release builds. Contracts exercise normalization,
invalid inputs/overflow, identity mixing, ordering, disabled flow, owned logits,
128 successive token operations, sequence isolation, capture/rewind/B failures,
unmatched patch, exceptions and rejection after discard. A filtered-layer KV
fixture uses production cache metadata operations without loading model weights;
it checks last-position removal, prefix preservation, re-insertion, wrong
sequence/position, shared source and mirror, multiple sequences, and SWA.
It does not prove tensor-level KV correctness. Model smokes supply that evidence.

## Prepared smokes (run separately)

Full tracing is always enabled. Keep artifacts outside the source directory:

```sh
# Model-free contracts and explicit model skip:
bash pocs/agent/recirculation/smoke.sh <build> <trace-dir>
# Model-backed correctness, 32 prompt tokens then greedy continuation to 128:
bash pocs/agent/recirculation/smoke.sh <build> <trace-dir> <model.gguf>
# Teacher-forced loss on held-out text (at least 129 tokens):
bash pocs/agent/recirculation/smoke.sh <build> <trace-dir> <model.gguf> <held-out.txt>
```

The wrapper archives revision, tracked diff and PoC sources, CTest output,
model stdout/stderr and JSONL. The binary requires `--trace` for model execution
and returns skip code 77 without `--model`. `--source`, `--destination`,
`--alpha`, `--beta`, and `--steps` (128-512) select explicit experiments.
Every token emits phase results, position, input token, norm diagnostics,
rewind/patch/commit status and timings. Comparison records include the entire
patch and measured logit differences. Failures emit a terminal failure record.
Model identity includes canonical file path, size and modification time;
build revision is accompanied by an explicit worktree-snapshot requirement.

The correctness smoke compares ordinary decode with disabled and identity
mixtures, and compares B to an independent single-pass patch-only replay
context at every token. At positions 0, 31 and the final position, a new context
replays the complete patched history and independently checks A's logits.
A new sequence is checked for isolation. A real CPU abort in B must discard
the context and reject reuse; wrong sequence/position patches must not match.
Numerical tolerance is per logit:
`abs(a-b) <= 1e-4 + 1e-4*max(abs(a),abs(b))` on CPU. Any mismatch fails.
The reference and identity arms share only model weights, not KV or hooks.

Optional `--cases-file <jsonl>` evaluates state tracking using separate fresh
baseline/recirculation contexts, greedy decoding and at most 64 generated tokens:

```json
{"prompt":"A key starts in a box. Mira moves it to a bag. Reply with only its current location.","expected":"bag"}
```

Results record full answers, exact match after trimming whitespace, time to
first token, total time, and generated count. Use externally prepared held-out
cases; keep parameter tuning material separate. The interface imposes a 64-case
budget and 512-token prompt budget. No built-in cases imply benchmark accuracy.

Teacher-forced baseline and recirculation use identical supplied tokens and
report mean loss. Loss on the built-in prompt is only diagnostic. Token timing
records support cost comparison between arms; end-to-end correctness time
includes reference overhead. The summary reports model/context/compute buffer
bytes for the active context, not peak process RSS. Multi-context reference
smokes consume substantially more memory than a single-arm inference run.

## Targeted state-transfer evaluation

The authored development and held-out case files are under `data/`. They cover
object movement, changed spatial relations and contextual meaning changes.
Each case includes its task type, exact critical token text, expected and
contrastive continuations, and a predetermined donor of a different task type
for the norm-matched control. The loader renders the
model's default system/user chat template, verifies exact token round-trip and
locates the last token touched by the update text. Ambiguous anchors, a change
to prompt tokenization at the continuation boundary, missing donors or invalid
layer settings fail explicitly.

Run Qwen2.5 1.5B in two separate invocations. Keep selection files and traces
outside the source tree. Evaluation reads the locked selection and never tunes
on the held-out cases.

```sh
mkdir -p <trace-dir>
<build>/bin/llama-recirculation-poc --model ~/models/Qwen2.5-1.5B-Instruct-Q4_K_M.gguf \
  --experiment-mode tune --dev-cases-file pocs/agent/recirculation/data/development.jsonl \
  --selection-file <trace-dir>/selection.json --trace <trace-dir>/development.jsonl
<build>/bin/llama-recirculation-poc --model ~/models/Qwen2.5-1.5B-Instruct-Q4_K_M.gguf \
  --experiment-mode evaluate --eval-cases-file pocs/agent/recirculation/data/evaluation.jsonl \
  --selection-file <trace-dir>/selection.json --trace <trace-dir>/evaluation.jsonl
```

Tuning sweeps three source/destination input-layer pairs derived from model depth
and `alpha` values `0.03`, `0.1`, `0.2`, always with `beta=1`. It selects the
highest mean development change in total answer margin over baseline. Ties use
the listed pair and dose order. Evaluation reports baseline, every-token replay,
targeted replay and norm-matched control. Each continuation score is the sum of
token log probabilities; the margin is expected total minus incorrect total.
Each choice is scored in a fresh context. Token traces include arm, position,
patch outcome, norms and timings. Summaries include expected-answer preference,
changes against baseline/control, elapsed scoring time and active context
memory. These small authored sets are a mechanism probe, not a general quality
benchmark.

The model-free path runs the contract tests and records a model skip:

```sh
bash pocs/agent/recirculation/smoke.sh <build> <trace-dir>
```

Model smokes run separately and require an explicit model.

## Findings and verification (2026-11-21)

Contract, runner and memory tests passed (3/3), and 128-token correctness smokes completed for Qwen2.5 1.5B Q4_K_M and Qwen3 0.6B Q8_0. Model-specific conclusions are limited to these models, their quantizations and CPU configuration. Phi3 has graph hooks but was not model-verified in these runs.

On six held-out authored cases per model, Qwen3's development-selected pair 7 -> 2 at alpha 0.03 improved mean answer margin from 0.8304 to 0.9211; four cases improved and two regressed. The geometry-ranked pair 21 -> 7 at alpha 0.2 decreased it to 0.6024. Qwen2.5's geometry-ranked pair 14 -> 4 at alpha 0.03 changed mean margin from 4.3672 to 4.3499, with three cases improving and three regressing. Expected-answer preference remained 3/6 for Qwen3 and 6/6 for Qwen2.5. Different model sizes and quantizations prevent an isolated architecture comparison.

In the repair proxy, Qwen3 had three baseline failures. The selected pair improved the answer margin by 0.2170, 0.2536 and 0.2260 respectively, without changing the preferred answer. That is a measurable continuous improvement for those comparisons; it is not evidence of a solved task or a saved reflection round. Qwen2.5 had no baseline failures, so its repair branches were not exercised. Every-token replay preserved the baseline preference count on both models.

These are exploratory results on small, authored fixed-answer fixtures. Margin is the sum of expected continuation log probabilities minus the sum for one incorrect continuation; answer length and the chosen alternative affect it. The geometry heuristic is unvalidated, and no concept-reference direction, real code-refactoring verifier, generalized benefit or resonance has been established. The full experiment traces and input hashes are needed to reproduce the reported measurements.

### Single-position propagation measurement

Evaluation reports now include `expected_path_lag_effects` for each case. All arms teacher-force the same prompt and expected continuation from fresh contexts. Only the targeted arm and its matched control patch the selected update position. Lag 1 is the probability of the token immediately after that position, read from Pass A's logits; it should have zero treatment effect because Pass B's logits are not exposed. Later lags can reflect the changed KV history. The reported curve includes the prompt suffix as well as the expected continuation, with absolute token positions and cumulative log probability gain. The incorrect continuation remains part of the existing answer-margin comparison.

`logprob_gain_vs_baseline` is treatment minus baseline log probability; positive means lower token loss. `logprob_gain_vs_control` compares with the predetermined donor control. These are paired measurements on a fixed token path, not free-generation accuracy. `relative_patch_norm` is the actual replacement displacement divided by destination norm; unavailable zero-norm ratios are null. No concept reference direction is assumed or fabricated.

Inspect the full lag curve and regressions before claiming useful propagation. Select layer pairs and dose on development data only and freeze them for evaluation. The curve does not establish resonance or general model improvement.

### Original bounded experiment

The following describes the original experiment and its historical results. The current wrapper runs the v2 comparison described below.

Run `bash pocs/agent/recirculation/experiment.sh BUILD_DIR MODEL.gguf OUTPUT_DIR` after building `llama-recirculation-poc` and the three contract targets. This serial CPU experiment archives input hashes and experiment sources, runs development selection, then evaluates locked configurations and extracts `report.json`. It can take substantial time because each answer branch uses a fresh context.

Three layer pairs are derived from model depth (source at one, two and three quarters of depth; destination at one third of source). Development captures rank pairs with `max(0, cosine) * (1 - cosine)`, averaged across cases. This heuristic favors some alignment and some novelty; it is not a validated concept or safety metric. All pairs are tested with alpha 0.03, 0.1 and 0.2, beta 1. Dose is selected separately for each pair using development answer-margin gain. Held-out reports compare the geometry-ranked pair, the first distinct fixed pair, and the overall development margin winner. Each report includes baseline, every-token, targeted and donor-control arms and the future-token gain curve. The comparison is exploratory: it does not establish statistical significance or paper equivalence. No concept reference directions are available in these fixtures, so concept-transfer cosine is intentionally unavailable.

### Conditional repair and persistent-context scenario

Use `--experiment-mode repair --eval-cases-file FILE --selection-file LOCKED_SELECTION` with `--model` and `--trace`. The locked development selection is reused; overlapping development/evaluation IDs are rejected. Each case runs baseline and an every-token persistent connection. Baseline failures (answer margin <= 0) additionally run a plain deterministic retry, a single-position recirculation retry and a reflection prompt containing the predetermined failed candidate and generic failure feedback. The expected answer is never included in feedback. All retries use fresh contexts and replay the same prefix. The report records rescues, persistent regressions and scoring costs. Plain deterministic retry is an identity control, not an exploration baseline.

This is a forced-choice proxy on the existing state-tracking fixtures, not a generated-code refactoring benchmark. A positive margin is the experimental verifier. Reflection is a prompted reconsideration, not the agent reflection runtime. `reflection_avoided_proxy` describes a margin sign change only. `retry_chain_us` includes baseline, recirculation retry and reflection when needed; it excludes external verification. The report is emitted as a `repair_scenario` JSONL event. Do not promote a persistent connection from these small fixtures.

### Low-dose response comparison (v2)

`experiment.sh` now uses the separate authored `development-v2.jsonl` and `evaluation-v2.jsonl` sets (24 cases each, eight per task type). Original fixtures remain historical references. These sets share task templates but use distinct scenarios; this is still a small mechanism probe with limited independence, not a general reasoning benchmark.

Tuning includes alpha 0.01, 0.03, 0.1 and 0.2 over the same three candidate pairs. `analysis.py lock` creates six frozen comparisons: cosine, development margin winner and `low_dose_response`, each at common alpha 0.01 and its development-selected dose. Low-dose response ranks observed margin gain at 0.01. Dividing by 0.01 yields the same ranking; this is not a general derivative or Jacobian. Higher-dose rank agreement is reported from development measurements only. Evaluation reuses identical configurations without repeated inference and rejects overlapping development/evaluation IDs. Older selection files retain their previous evaluation behavior.

`analysis.py report` reports both continuation branches, token and cumulative effects, continuation boundaries, first numerical effect lag, median and mean paired gains, negative outcomes per task type, and paired exploratory percentile bootstrap intervals (10,000 resamples, seed 1729, no multiple-comparison correction). Lag 1 equality applies only to targeted interventions with identical prior KV, not every-token replay. Curves on diverging answer paths remain separate. Retention ratios with nonpositive selected-dose gain are null; negative cases remain in the report.

The locked holdout is evaluated once per model after data and choices are frozen. Do not retune from its results. A necessary implementation correction requires an explicitly documented replacement run. Use CPU inference for comparability with historical results. No production activation, concept reference, adaptive dose or resonance model is added.

#### Preliminary Qwen3 v2 results

The locked v2 evaluation for Qwen3 0.6B Q8_0 completed on 24 held-out authored cases. The two primary comparisons below report expected-versus-incorrect answer margin changes against the no-intervention baseline. They are paired, fixed-path measurements, not free-generation accuracy.

| Method | Comparison | Source -> destination | Alpha | Mean gain | Median gain | Improved / regressed | Exploratory 95% paired bootstrap interval |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Cosine | Common dose | 21 -> 7 | 0.01 | +0.0536 | +0.0357 | 14 / 10 | [-0.0241, +0.1300] |
| Low-dose response | Common dose | 21 -> 7 | 0.01 | +0.0536 | +0.0357 | 14 / 10 | [-0.0241, +0.1300] |
| Development margin | Common dose | 7 -> 2 | 0.01 | +0.0383 | +0.0957 | 15 / 9 | [-0.0220, +0.0938] |
| Development margin | Selected dose | 7 -> 2 | 0.10 | +0.0463 | +0.0353 | 14 / 10 | [-0.0378, +0.1487] |

Cosine and low-dose response selected the same pair and selected dose, so this run cannot distinguish their outcomes. The difference between the cosine and margin-selected pairs at the common dose was +0.0154 in favor of cosine. The intervals above include zero and are exploratory without multiple-comparison correction. The small, templated fixtures do not establish a general improvement, resonance, or saved reflection round. Qwen2.5's v2 experiment is still running; no cross-model conclusion is available yet. The original six-case findings above are a separate historical experiment.
