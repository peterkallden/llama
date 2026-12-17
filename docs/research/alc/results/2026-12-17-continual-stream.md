# Continual stream: actual behavior and replay retention

Three eight-observation updates compare a frozen geometric rank 8 predictor, warm proximal updates without explicit replay, and updates with eight replay observations. Both learners have the same predictor size and retain up to 16 replay records. Sum-loss penalties 0.01/0.02 match mean-loss prior strength 0.00125 for 8 versus 16 training rows. No learner or checkpoint is selected from evaluation outcomes.

The old 16 fitting cases seed replay. Previous calibration 24 cases are explicitly repurposed as the learning stream in fixed file order. Previous base800 evaluation 16 cases are never ingested. These are reused engineering contexts, not a new independent generalization study; base700 remains unused. All checkpoint artifacts precede all downstream evaluation.

KL measures deviation from original distributions, not answer correctness. All task results below use the original A/B choices and external fixed-case verifier. Continuation uses three original-reference-forced tokens after one boundary replacement, not free-running responses or repeated approximation.

## Stage trajectories

Stage 0 is the common frozen baseline. The frozen predictor is unchanged at later stages. Every row uses actual native KL, not a sensitivity forecast.

| Model/layer | Cohort | Stage | Method | Contexts | Endpoint mean KL | Continuation mean KL | Correct | Corrections / regressions vs frozen | Geometric MSE |
|---|---|---:|---|---:|---:|---:|---:|---|---:|
| q3-gpu-L0 | old | 0 | frozen | 16 | 0.00171584798 | 0.00238998845 | 11/16 | 0 / 0 | 1.40303897e-06 |
| q3-gpu-L0 | old | 1 | no_replay | 16 | 0.00263287733 | 0.00167635045 | 11/16 | 0 / 0 | 1.5921462e-06 |
| q3-gpu-L0 | old | 1 | replay | 16 | 0.00233083423 | 0.0017713331 | 11/16 | 0 / 0 | 1.46509256e-06 |
| q3-gpu-L0 | old | 2 | no_replay | 16 | 0.00229872558 | 0.00185277593 | 11/16 | 0 / 0 | 1.6367637e-06 |
| q3-gpu-L0 | old | 2 | replay | 16 | 0.00184949486 | 0.00235375722 | 11/16 | 0 / 0 | 1.4894907e-06 |
| q3-gpu-L0 | old | 3 | no_replay | 16 | 0.00265268768 | 0.00219063255 | 11/16 | 0 / 0 | 1.60214356e-06 |
| q3-gpu-L0 | old | 3 | replay | 16 | 0.00242819295 | 0.00231174794 | 11/16 | 0 / 0 | 1.49779878e-06 |
| q3-gpu-L0 | stream | 0 | frozen | 24 | 0.00192116646 | 0.00204155688 | 17/24 | 0 / 0 | 6.82312568e-06 |
| q3-gpu-L0 | stream | 1 | no_replay | 24 | 0.00191307006 | 0.0021086405 | 17/24 | 0 / 0 | 6.697492e-06 |
| q3-gpu-L0 | stream | 1 | replay | 24 | 0.00223445296 | 0.00192455304 | 17/24 | 0 / 0 | 6.63828506e-06 |
| q3-gpu-L0 | stream | 2 | no_replay | 24 | 0.00203812164 | 0.00241212546 | 17/24 | 0 / 0 | 6.68047457e-06 |
| q3-gpu-L0 | stream | 2 | replay | 24 | 0.0028930151 | 0.00219242467 | 17/24 | 0 / 0 | 6.6043392e-06 |
| q3-gpu-L0 | stream | 3 | no_replay | 24 | 0.00255309305 | 0.00200427126 | 17/24 | 0 / 0 | 6.659559e-06 |
| q3-gpu-L0 | stream | 3 | replay | 24 | 0.00221223657 | 0.0021761723 | 17/24 | 0 / 0 | 6.58249616e-06 |
| q3-gpu-L0 | diagnostic | 0 | frozen | 16 | 0.00337233801 | 0.0018541197 | 11/16 | 0 / 0 | 6.51674847e-06 |
| q3-gpu-L0 | diagnostic | 1 | no_replay | 16 | 0.0025026821 | 0.001658626 | 11/16 | 0 / 0 | 6.50375929e-06 |
| q3-gpu-L0 | diagnostic | 1 | replay | 16 | 0.00267487388 | 0.00202661565 | 11/16 | 0 / 0 | 6.49846036e-06 |
| q3-gpu-L0 | diagnostic | 2 | no_replay | 16 | 0.00273602201 | 0.00184580864 | 11/16 | 0 / 0 | 6.57758646e-06 |
| q3-gpu-L0 | diagnostic | 2 | replay | 16 | 0.00341018877 | 0.00184071371 | 11/16 | 0 / 0 | 6.51565336e-06 |
| q3-gpu-L0 | diagnostic | 3 | no_replay | 16 | 0.00306587329 | 0.00183214849 | 11/16 | 0 / 0 | 6.5868438e-06 |
| q3-gpu-L0 | diagnostic | 3 | replay | 16 | 0.00275251966 | 0.00219840903 | 11/16 | 0 / 0 | 6.50474147e-06 |
| q25-gpu-L14 | old | 0 | frozen | 16 | 0.000648313074 | 0.00116740578 | 12/16 | 0 / 0 | 0.00120763834 |
| q25-gpu-L14 | old | 1 | no_replay | 16 | 0.000658225544 | 0.0012562847 | 12/16 | 0 / 0 | 0.00129362055 |
| q25-gpu-L14 | old | 1 | replay | 16 | 0.000490234723 | 0.00131132573 | 12/16 | 0 / 0 | 0.00123062163 |
| q25-gpu-L14 | old | 2 | no_replay | 16 | 0.000752142754 | 0.00114650926 | 12/16 | 0 / 0 | 0.00128393951 |
| q25-gpu-L14 | old | 2 | replay | 16 | 0.000668215221 | 0.00114655423 | 12/16 | 0 / 0 | 0.00123604473 |
| q25-gpu-L14 | old | 3 | no_replay | 16 | 0.000734872173 | 0.00128505261 | 12/16 | 0 / 0 | 0.00129188426 |
| q25-gpu-L14 | old | 3 | replay | 16 | 0.000491451878 | 0.00121871691 | 12/16 | 0 / 0 | 0.00124721112 |
| q25-gpu-L14 | stream | 0 | frozen | 24 | 0.00166053939 | 0.00178414556 | 15/24 | 0 / 0 | 0.00478467326 |
| q25-gpu-L14 | stream | 1 | no_replay | 24 | 0.0016278534 | 0.00200927946 | 15/24 | 0 / 0 | 0.00476906509 |
| q25-gpu-L14 | stream | 1 | replay | 24 | 0.00211455796 | 0.00181608946 | 15/24 | 0 / 0 | 0.00474212301 |
| q25-gpu-L14 | stream | 2 | no_replay | 24 | 0.00191924402 | 0.00177044411 | 15/24 | 0 / 0 | 0.0047352245 |
| q25-gpu-L14 | stream | 2 | replay | 24 | 0.00171807812 | 0.00177786842 | 15/24 | 0 / 0 | 0.00470402159 |
| q25-gpu-L14 | stream | 3 | no_replay | 24 | 0.0018877113 | 0.00164698186 | 15/24 | 0 / 0 | 0.0047395306 |
| q25-gpu-L14 | stream | 3 | replay | 24 | 0.00200161912 | 0.0018329046 | 15/24 | 0 / 0 | 0.00467498258 |
| q25-gpu-L14 | diagnostic | 0 | frozen | 16 | 0.000773151645 | 0.00173732763 | 11/16 | 0 / 0 | 0.00577084926 |
| q25-gpu-L14 | diagnostic | 1 | no_replay | 16 | 0.00137377705 | 0.00177848313 | 10/16 | 0 / 1 | 0.00576988039 |
| q25-gpu-L14 | diagnostic | 1 | replay | 16 | 0.00126788005 | 0.00182242249 | 10/16 | 0 / 1 | 0.00574729056 |
| q25-gpu-L14 | diagnostic | 2 | no_replay | 16 | 0.00143825134 | 0.00172898893 | 10/16 | 1 / 2 | 0.00576860711 |
| q25-gpu-L14 | diagnostic | 2 | replay | 16 | 0.00133353393 | 0.00188666046 | 10/16 | 0 / 1 | 0.00574725689 |
| q25-gpu-L14 | diagnostic | 3 | no_replay | 16 | 0.00150596817 | 0.00187787611 | 11/16 | 1 / 1 | 0.0058096831 |
| q25-gpu-L14 | diagnostic | 3 | replay | 16 | 0.00130740034 | 0.00178604531 | 10/16 | 0 / 1 | 0.00574939996 |

## Final-stage paired comparisons

Differences are replay minus no replay. Negative KL differences mean closer distributions to original execution. Correct-count differences can have a different sign. Intervals use 1,000 whole-context resamples, seed 113, with 5th/95th percentiles; these are descriptive on small reused samples without multiple-comparison/population guarantees or acceptance gates.

| Scope | Cohort | Endpoint difference | Endpoint 90% interval | Continuation difference | Continuation 90% interval | Correct-count difference |
|---|---|---:|---|---:|---|---:|
| q3-gpu-L0 | old | -0.000224494729 | [-0.0014983145934688111, 0.001270714762016306] | +0.000121115394 | [-0.00038264282535730847, 0.0006932733764844583] | +0 |
| q3-gpu-L0 | stream | -0.000340856476 | [-0.0012971075720442041, 0.0004083064846731558] | +0.000171901041 | [-8.52631228964708e-05, 0.0004469688947837823] | +0 |
| q3-gpu-L0 | diagnostic | -0.00031335363 | [-0.0015449001839445643, 0.0005888943162977989] | +0.000366260536 | [3.7037659131837453e-05, 0.0006951720760353734] | +0 |
| q25-gpu-L14 | old | -0.000243420294 | [-0.0005252046607669234, 1.878670861338417e-05] | -6.63356968e-05 | [-0.00015461433771193125, 2.3421297167673798e-05] | +0 |
| q25-gpu-L14 | stream | +0.000113907817 | [-0.0001207413272622056, 0.0003568896034005694] | +0.000185922746 | [6.26001342158147e-05, 0.0003131615624917138] | +0 |
| q25-gpu-L14 | diagnostic | -0.000198567831 | [-0.0006943038690569376, 0.00015920756752884135] | -9.18307992e-05 | [-0.00022413409461498953, 4.6264545077372774e-05] | -1 |

## Adaptation on the next batch before and after exposure

These are training-exposure diagnostics: the same 8 stream cases immediately before versus after their update. They do not measure independent generalization. Remaining future stream cases and already-seen prefixes at each stage are available separately in JSON.

| Scope | Batch | Method | Endpoint before | Endpoint after | Continuation before | Continuation after | Correct before/after |
|---|---:|---|---:|---:|---:|---:|---|
| q3-gpu-L0 | 1 | no_replay | 0.00218326102 | 0.00250437693 | 0.00209425231 | 0.00186904505 | 6/8 → 6/8 |
| q3-gpu-L0 | 1 | replay | 0.00218326102 | 0.00291284395 | 0.00209425231 | 0.00183622751 | 6/8 → 6/8 |
| q3-gpu-L0 | 2 | no_replay | 0.00150064916 | 0.00194255743 | 0.00194767759 | 0.00194535721 | 5/8 → 5/8 |
| q3-gpu-L0 | 2 | replay | 0.00102651915 | 0.00251364339 | 0.00190837765 | 0.00184961797 | 5/8 → 5/8 |
| q3-gpu-L0 | 3 | no_replay | 0.00221624793 | 0.00314726233 | 0.00326408165 | 0.00223920234 | 6/8 → 6/8 |
| q3-gpu-L0 | 3 | replay | 0.0027899332 | 0.0027419793 | 0.00227423707 | 0.00272243661 | 6/8 → 6/8 |
| q25-gpu-L14 | 1 | no_replay | 0.00112004935 | 0.00122465105 | 0.00195492623 | 0.00235621213 | 7/8 → 7/8 |
| q25-gpu-L14 | 1 | replay | 0.00112004935 | 0.00174572339 | 0.00195492623 | 0.00196052992 | 7/8 → 7/8 |
| q25-gpu-L14 | 2 | no_replay | 0.00119774494 | 0.00152614778 | 0.00155180745 | 0.00126765933 | 4/8 → 4/8 |
| q25-gpu-L14 | 2 | replay | 0.00143090547 | 0.00142281288 | 0.00154168592 | 0.00139122027 | 4/8 → 4/8 |
| q25-gpu-L14 | 3 | no_replay | 0.00288221722 | 0.00317109076 | 0.0021466225 | 0.00193816903 | 4/8 → 4/8 |
| q25-gpu-L14 | 3 | replay | 0.00254933231 | 0.00343042904 | 0.00202627079 | 0.00215099146 | 4/8 → 4/8 |

## Replay composition, cost and size

Only encoder parameters update. Old/fresh observations are original teacher states. Parameter bytes are identical across methods/stages; replay and full-history storage are separate. The no-replay control retains memory for comparable storage accounting but never uses it for the update. Sampling draws differ, so reservoir contents need not coincide. Update wall time includes local serialization/store operations; training_seconds is the component training diagnostic. Neither is production latency or a net speedup claim.

| Scope | Method | Stage | Predictor bytes | Retained old / stream | Replay JSON bytes | Store bytes | Observe seconds | Update seconds | Training seconds |
|---|---|---:|---:|---|---:|---:|---:|---:|---:|
| q3-gpu-L0 | no_replay | 1 | 73764 | 11 / 5 | 981243 | 2104058 | 0.113149 | 0.2923 | 0.0178191 |
| q3-gpu-L0 | no_replay | 2 | 73764 | 7 / 9 | 981683 | 3156815 | 0.113602 | 0.295366 | 0.0182408 |
| q3-gpu-L0 | no_replay | 3 | 73764 | 4 / 12 | 982246 | 4210159 | 0.114461 | 0.294354 | 0.0145155 |
| q3-gpu-L0 | replay | 1 | 73764 | 8 / 8 | 981168 | 2104005 | 0.114512 | 0.388533 | 0.0360758 |
| q3-gpu-L0 | replay | 2 | 73764 | 6 / 10 | 981650 | 3156716 | 0.114525 | 0.483028 | 0.133344 |
| q3-gpu-L0 | replay | 3 | 73764 | 6 / 10 | 982215 | 4210017 | 0.118112 | 0.371443 | 0.0299755 |
| q25-gpu-L14 | no_replay | 1 | 110628 | 11 / 5 | 1422582 | 3055152 | 0.203663 | 0.590151 | 0.0599527 |
| q25-gpu-L14 | no_replay | 2 | 110628 | 7 / 9 | 1423334 | 4583840 | 0.243502 | 0.533342 | 0.0442592 |
| q25-gpu-L14 | no_replay | 3 | 110628 | 4 / 12 | 1424002 | 6113238 | 0.166035 | 0.545426 | 0.042842 |
| q25-gpu-L14 | replay | 1 | 110628 | 8 / 8 | 1422543 | 3055118 | 0.160362 | 0.563787 | 0.101694 |
| q25-gpu-L14 | replay | 2 | 110628 | 6 / 10 | 1422883 | 4583362 | 0.170569 | 0.547888 | 0.0430689 |
| q25-gpu-L14 | replay | 3 | 110628 | 6 / 10 | 1423336 | 6112077 | 0.168553 | 0.495975 | 0.0389792 |

## Measured fixed-budget frontiers

Stage 3 frontiers below use actual endpoint mean KL, actual continuation mean KL and FP32 parameter bytes. No acceptance policy or winner is supplied. Task accuracy/max-error objectives can give different frontiers. All earlier stages are retained in the JSON.

| Scope | Cohort | Final-stage frontier |
|---|---|---|
| q3-gpu-L0 | old | frozen, no_replay_s3, replay_s3 |
| q3-gpu-L0 | stream | frozen, no_replay_s3 |
| q3-gpu-L0 | diagnostic | no_replay_s3, replay_s3 |
| q25-gpu-L14 | old | frozen, replay_s3 |
| q25-gpu-L14 | stream | frozen, no_replay_s3 |
| q25-gpu-L14 | diagnostic | frozen |

## Concrete changed answers

All cases where either adaptive method differs from the frozen sideband are listed, at every stage. Text expands the chosen offered alternative; it is not free-generated prose. Original-reference choices and all unchanged cases remain in JSON.

| Scope | Cohort | Stage | Question | Expected | Frozen | No replay | Replay |
|---|---|---:|---|---|---|---|---|
| q25-gpu-L14 | diagnostic | 2 | Sort ascending: 814,807,810. | A: 807,810,814 | B: 814,810,807 | A: 807,810,814 | B: 814,810,807 |
| q25-gpu-L14 | diagnostic | 3 | Sort ascending: 814,807,810. | A: 807,810,814 | B: 814,810,807 | A: 807,810,814 | B: 814,810,807 |
| q25-gpu-L14 | diagnostic | 1 | Sort ascending: 822,815,818. | B: 815,818,822 | B: 815,818,822 | B: 815,818,822 | A: 822,818,815 |
| q25-gpu-L14 | diagnostic | 2 | Sort ascending: 822,815,818. | B: 815,818,822 | B: 815,818,822 | A: 822,818,815 | A: 822,818,815 |
| q25-gpu-L14 | diagnostic | 3 | Sort ascending: 822,815,818. | B: 815,818,822 | B: 815,818,822 | A: 822,818,815 | A: 822,818,815 |
| q25-gpu-L14 | diagnostic | 1 | Set: red815,blue815. Remove red815. Remaining? | A: blue815 | A: blue815 | B: red815 | A: blue815 |
| q25-gpu-L14 | diagnostic | 2 | Set: red815,blue815. Remove red815. Remaining? | A: blue815 | A: blue815 | B: red815 | A: blue815 |

## Integrity and scope

Measured 112 model-context pairs and 3584 candidate/token comparisons with 112 checkpoint checks and 112 replay checks. Sensitivity profiles collected: 0. Frozen and identity outputs exactly reproduce cached records in all cohorts and token steps. Native elapsed time sums to 789.974s; total experiment time after input registration is 883.779s. GNU time captures full pipeline time, peak RSS and reference/model-loading work.

Both dense-Qwen scopes use the existing native probe engine, serial GPU execution, automatic fitting, eight CPU threads, context 128 and F16 KV. Original model files, source/input bindings, checkpoint artifacts and learner states are rechecked. Runtime shared libraries match prior refactor checks. All data roles, batch order, penalty normalization and sampling settings are fixed before evaluation. No retuning follows any result.

This study tests this particular fixed-decoder proximal learner on a short reused stream. It does not establish a general absence of forgetting, novel agent capabilities, long-run stability, teacher-independent operation or a production request-boundary connection. The no-replay control retains the old parameter prior and is not training from scratch. Answer correctness and output-distribution preservation must remain separate when interpreting changes.
