# Connected phase planning - Luna check

Tested commit: `61995b428d`. One fresh chat used the same original settings.txt prompt, Python answer, source, model and budgets as the prior successful run. The disposable file was restored to `language=unset`. Only private test services were started and stopped. No implementation or test configuration was changed during this evaluation.

## Result

The real browser displayed the clarification and exact operation review. An independent filesystem read confirmed unchanged bytes before the test driver approved the patch. The post-change read and independent file check confirmed `language=Python` with a newline. The host task completed with accepted review and no budget limit.

The final answer nevertheless stated that evidence did not establish host review before editing. The browser observation establishes that review and approval actually occurred. Therefore file correctness passed, but the final process account has a misleading qualification. Do not describe this as an unqualified behavioral pass.

## Comparison

| Metric | Prior successful run | Connected planning check |
| --- | ---: | ---: |
| Generation calls | 16 | 28 |
| Route selections | 2 | 2 |
| Planner calls | 5 | 6 |
| Reasoning calls | 3 | 9 |
| Reflection calls | 5 | 6 |
| Draft calls | 1 | 3 |
| Reported prompt tokens | 70400 | 111490 |
| Reported completion tokens | 3187 | 3645 |
| Reported total tokens | 73587 | 115135 |

Prompt usage includes cached tokens and is not billed cost. These are single stochastic runs, not an estimate of average performance or an isolated causal comparison. This check provides no evidence of an overall efficiency improvement.

## Observations

The first plan did connect source inventory to file reading using `$sources.default_source`. The model also planned several reasoning steps describing work that required tools. Its verification reasoning could not read the file, so a later plan still needed a concrete read operation. The patch plan similarly scheduled reasoning about post-change verification instead of a read.

After patch and readback, the model repeatedly treated review-before-edit as an unestablished process requirement. It generated further reasoning/planning and multiple drafts before finally reporting the limitation. This accounts for a visible part of the additional work, but the exact distribution of token overhead has not been instrumented.

The next investigation should trace the approved-operation receipt through saved observations and the planner/reflection projections. Establish whether the host decision and its order are absent, omitted by projection, or present but misunderstood. Supply factual host evidence if missing; do not make a model assertion substitute for approval. A second issue is the model's use of reasoning steps as placeholders for reads or writes; existing step-mode descriptions should make their execution semantics clearer. No keyword router or automatic grant is justified by this result.

The run summary is in `luna-phase-chain-summary.json`. Raw private generation logs and terminal status remain under `/tmp/agent-interaction-followup-luna-bvvvl1k3/`; the prior run was retained with the `baseline-finalization-` prefix. Credentials and local authorization data were not copied into Git. No push or production restart occurred.


## Follow-up correction

The adapter saved first-party approval and the prepared-operation fingerprint in the durable change receipt, but omitted them from the `workspace.patch` tool result. The ordinary evidence projection therefore could not show that fact without a separate receipt read. After successful authorized dispatch, the tool result now includes the same approval object as the receipt. An operation without first-party approval does not get this field. The model planner also receives an explicit reminder that reasoning steps cannot execute reads, writes or verification tools.

The adapter test checks both the approved and unapproved results; the plan-context test checks that the approval authority and fingerprint survive evidence rendering. The real daemon/web review-chain test, chat-routing test and adapter test passed. These checks do not prove that Luna will interpret the evidence correctly or that the change reduces inference cost; a fresh model run is needed.


## Host-gate clarification: live Luna rerun

With commit `af31c7b856`, the same isolated prompt and Python choice completed through native review, approval, patch, readback and accepted final response. The file was independently observed as `language=unset` before approval and `language=Python` afterward. Luna did not assert an approval-order gap in its final answer. The run used 9 generation calls: {'route_selection': 2, 'planner': 2, 'reasoning': 2, 'reflection': 2, 'draft': 1}. Reported usage was 32574 prompt and 1322 completion tokens; prompt tokens include cached tokens. This is one stochastic run, not proof of a general efficiency gain. The previous failure remains documented above.
