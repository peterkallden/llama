# Luna native interaction acceptance - 2026-12-05

Status: the original browser prompt completed with real Luna inference in an isolated test environment. This validates the tested native question/review/write/readback chain, not every workflow or model.

## Observed failure and correction

After the previously pending Python/Rust question was answered with Python, Luna located the authorized source, read settings.txt and prepared the exact replacement. The trusted operation-review UI displayed `language=unset` before and `language=Python` after. An independent filesystem read confirmed the original bytes were unchanged before approval. After approval, the patch and post-change read succeeded.

The first run still ended with `response.verification_incomplete`: `reflection rejected the response without a supported correction`, even though the model accepted all method phases. The runtime had correctly withheld the final draft during a compact intermediate work review. When that review closed all remaining phases, however, `method_work_review` still prevented answer acceptance and the runtime fell through to rejection with no correction.

A deterministic runtime contract test reproduced the failure before the correction (with one final-review round it failed as `response rejected; no review budget remains for a repaired answer`). The correction treats this as a work-to-answer transition: only after validated phase closure, no outstanding mandatory execution, no blockers and an accept verdict without plan mutations, the next existing iteration generates a real final draft. That draft receives its own final review. The compact placeholder is never returned as the answer. No extra execution budget is created, and no authorization or source scope is changed.

The regression requires one compact work review, exactly one actual draft and one separate final review, without replanning or repeating tools. The same scenario is included in the existing development-method functional smoke.

## Fresh real-model rerun

A new chat used the unchanged original prompt, restored disposable `settings.txt`, same approved directory source, same Luna model and same runtime budgets. Only the isolated test services were restarted. No production service was restarted and no package was installed.

1. Luna requested Python/Rust input through the native pre-plan question and waited.
2. The test driver selected Python under the user's test authorization.
3. Luna listed the authorized project sources and read the complete current file.
4. The host presented the exact one-line patch. The file still contained `language=unset` before approval.
5. The test driver approved that exact operation. The host applied it and Luna read the file again.
6. The daemon reported task status `completed`, `review_progress.accepted=true` and `limit_reached=false`.
7. The web displayed: `Updated settings.txt in the test project to language=Python. A complete read after the change confirmed that value. No tests or behavioral checks were run.` The original response uses Markdown code formatting around the file and value.
8. The independent filesystem check confirmed `language=Python` followed by a newline.

The native question was not repeated within the task. The planned tool chain contained one source inventory, two reads (before and after) and one patch. The successful model run is separate evidence from the scripted HTTP inference transport tests.

## Verification

- Affected CPU/Cozo components and the development-method smoke rebuilt using the existing ccache setup.
- Seven targeted CTests passed without skips: research driver, method phases, agent loop, native interaction, assignment operation, real daemon/web review chain and development-method functional smoke. See `finalization-ctest.txt`.
- The complete web review-chain test retained approval, rejection, cancellation, changed input, reattachment, duplicate approval and Cozo-restart checks.
- The web production build passed TypeScript validation and bundling. Its review text now distinguishes actual excerpt assessments from whole-task acceptance; an accepted task without excerpts no longer claims only quoted text was reviewed. The new wording was observed in the live browser.

## Cost and remaining findings

The fresh successful run made 16 generation calls: 2 route selections, 5 planner calls, 3 reasoning calls, 5 reflections and 1 final draft. Returned usage sums to 70,400 prompt tokens and 3,187 completion tokens (73,587 total). Prompt usage includes cached tokens; this is not a billed-cost estimate. See `luna-finalization-summary.json`.

Correctness is now demonstrated for this fixture, but the six-phase repository-change method is expensive for a one-line replacement. The model separately planned orientation, file inspection, patch preparation, verification and reporting, including reasoning steps that restated already available evidence. A subsequent efficiency change should reuse the existing planner and phase review, allowing the model to combine supported work and close phases from existing evidence. It should not add keyword-based routing or bypass host review. Compare identical tasks and multiple runs before claiming a token or latency improvement.

The terminal `turn_summary` describes the resumed segment: it lists patch/read tools but omits the earlier source inventory and reports zero source/evidence counters. It must not be used as whole-assignment accounting. Full-task evaluation here uses the retained generation log and independently verified file states. Aggregated assignment accounting remains a separate follow-up; this correction does not change those metrics.

The test covered one programming-language choice and one disposable file. Broader tasks, multiple questions and other models still need their own behavioral evaluation. Negative/restart paths have deterministic production-transport coverage, not independent live Luna replications in this sweep.

Private raw artifacts remain under `/tmp/agent-interaction-followup-luna-bvvvl1k3/`: pre-correction logs are prefixed `before-finalization-`, the fresh run is in `daemon.log`, and terminal host status is in `completed-status.json`. Local authorization data and model credentials are not copied into Git. No push or production restart was performed.
