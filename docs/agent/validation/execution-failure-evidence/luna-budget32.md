# Luna debug lifecycle: temporary 32-step diagnostic

Date: 2026-12-12. Baseline: `84cdfe91eb`.

The same no-edit addition-test investigation was repeated through the isolated
web adapter with Luna, fresh Cozo stores, a new approved project source and the
existing Podman development image. Only the Cozo plan store constructor's
`max_steps` was temporarily changed from 16 to 32. Dependency, observation,
tool-round and time limits were unchanged. The production/installed agent was
not restarted or replaced. The temporary source change was saved with the test
artifacts, then reverted and the ordinary daemon rebuilt.

## Observed outcome

The larger capacity was visible to continuation planning: the first continuation
advertised 26 available new steps after the initial six stored steps. This was
not a run that accidentally retained the old 16-step limit.

Luna discovered the issued adapter and captured a snapshot. Its first build
binding guessed `/source_snapshot` instead of the snapshot's `resource_uri`.
Bounded argument repair corrected that without changing source authority.
Configure and build passed; the deliberately failing addition CTest printed
`-1`. The resulting failed lifecycle receipt remained available for diagnosis.

The model inspected the receipt and output metadata, requested a failure
summary, and read the retained receipt and output. It then spent four reasoning
steps on executable availability. The later two reasoning-only slices added no
new external observations. No debugger was started in this run.

The final reflection request was rejected by the external inference service:
HTTP 400, `invalid_request_error`, code `pc_blocked`, message "Your request was
flagged by our safety system." No attempt was made to evade that rejection.
This was an external service failure, not exhaustion of the 32-step allowance,
and no full-chain pass is claimed. The isolated services were shut down.

## Measured cost

The test request took 57.21 seconds, excluding daemon startup and compilation.
The lifecycle receipt reports 697 ms of sandbox wall time. The remaining time
includes inference, transport and host orchestration; this measurement does not
separately attribute their latency. Reported CPU time was zero/unmeasured, so it
must not be interpreted as measured CPU consumption.

Provider-reported usage for successful responses:

| Purpose | Calls | Input tokens | Output tokens | Total tokens |
| --- | ---: | ---: | ---: | ---: |
| Route selection | 1 | 4,826 | 32 | 4,858 |
| Planning | 6 | 144,006 | 792 | 144,798 |
| Reflection and argument repair | 7 | 58,554 | 3,275 | 61,829 |
| Reasoning | 4 | 35,456 | 626 | 36,082 |
| Total | 18 | 242,842 | 4,725 | 247,567 |

The rejected final request has no reported usage and is excluded from that
sum. Cached input accounted for 6,610 tokens. These are token counts, not a
monetary estimate. Input was 98.1% of reported total tokens; repeated context,
tool contracts and accumulated evidence dominate the measured token traffic.
The planner's logged request bodies were capped at 65,536 bytes by tracing;
that trace cap is not evidence that the actual transmitted prompt was cut off.
The captured planner prompt explicitly included debug.start's rebuild contract.

The saved plan contains 16 steps: 11 tools, four reasoning steps and one final
response. Twelve steps completed, the lifecycle step remained failed as expected,
and three remained pending: the original failure-summary step, original debug
start and final response. Recovery added alternative work while the original
tail remained dependent on the failed lifecycle step. There were ten attempted
tool calls, including the binding failure and corrected retry of the same step;
these are not ten distinct stored steps.

The plan has 31 observations. Twelve are response/method review records, which
already use the separate workflow-control allowance. Ordinary evidence therefore
occupies 19 of 32 slots; total observation count alone would misleadingly imply
that this run nearly exhausted its evidence budget.

## Why work expands

1. **A result-field guess triggers repair.** The model uses a guessed snapshot
   output property even though the host later has the complete scoped snapshot.
   Validation prevents incorrect dispatch, but the repair requires another
   model round. This repeats the earlier `/source_snapshot_ref` mistake.
2. **Expected test failure enters general failure recovery.** The addition
   failure is valid reproduction evidence, but the tool returns a failed
   lifecycle step. Its original dependent tail stays pending while method
   continuation appends a different diagnostic chain. Preserve the failed test;
   distinguish this from a failed prerequisite such as configuration failure.
3. **Evidence is fetched in several slices.** Two metadata inspections, the
   failure-summary call and three resource reads are retained. The summary did
   not establish sufficient lifecycle detail, and a later read continued at an
   offset. Some reads are necessary because coverage is explicitly partial;
   the trace does not justify labeling all of them redundant.
4. **Review creates an unnecessary prerequisite.** Once reproduction is
   established, review/reasoning insist on proving that an old container binary
   is accessible before trying debug.start. That tool's existing contract says
   it rebuilds from the retained receipt and interprets program relative to the
   generated lifecycle tree. Accessibility of the old binary is therefore not
   a prerequisite of this launch route. `configured_not_probed` describes an
   untested adapter, not an observed unavailable backend.
5. **Equivalent reasoning evades the current progress guard.**
   `common_agent_method_validate_progress()` compares exact objective strings
   and result JSON. The repeated availability assessments use different words,
   so their lack of new source evidence does not trip the equality check.
6. **Every new slice adds planning and review traffic.** The model performed
   repeated review of the same unresolved debugger need. A closed reproduction
   verdict was retained and was not reopened in the later reviews; this is not
   evidence that all phase memory is lost. Handles such as `p1` are reassigned
   among ready phases, so their repeated spelling does not mean the same phase
   was repeatedly selected.

## Precise explanation of the previous 16-step failure

The previous saved plan had 13 steps, not 16. Its next proposed slice needed
four new steps, so preview validation rejected the 17-step candidate atomically.
Only three new slots remained. The planner schema permitted four total steps
because `model_max_steps` adds the number of eligible failed-step repairs to
remaining new-step capacity. An all-new four-step proposal fits that schema but
exceeds the actual addition budget. The regeneration again proposed four new
steps. The generic "plan step limit reached" message obscured the distinction
between stored steps and the rejected prospective slice.

## Recommended corrections, not implemented in this diagnostic

- Keep separate new-step and replacement budgets in planning and rejection
  feedback. Report used/maximum/requested additions. A replacement allowance
  must not silently permit extra additions.
- Reuse the existing host snapshot-binding seam for a uniquely eligible scoped
  snapshot. Give the model result roles or issued references instead of making
  it guess output property names; preserve ambiguity and explicit validation.
- Project the existing receipt-backed debug launch recipe clearly into retained
  evidence and review context. Reuse debug.start and its policy checks; do not
  add a file-access probe or require a preserved container binary for a rebuild.
- Extend the existing progress guard with phase, evidence revision and unresolved
  need, rather than relying solely on identical prose. After bounded reasoning
  with unchanged external inputs, require an actual evidence-producing step or
  an explicit blocked/limited outcome. No new semantic routing is needed.
- Keep completed/failing history as evidence, but distinguish superseded planned
  tails from current work. A reproduced failing test must never become a passed
  verification merely to unblock the scheduler.

A permanent capacity increase alone would allow more of the same loop. These
integration and projection corrections should precede another broad smoke.

## Local evidence and restoration

Disposable artifacts are under `/tmp/agent-luna-budget32-hx6qtdw5`: provider
trace, `corrected-result.json`, exported Cozo plans, `budget-analysis.json`,
`elapsed-seconds.txt` and `temporary-budget32.patch`. Build logs are
`/tmp/luna-budget32-build.log` and `/tmp/luna-budget32-restore-build.log`.
The ordinary eight focused runtime/adapter/routing/workflow CTests were rerun
after restoration; their result is recorded in the recovery report.
