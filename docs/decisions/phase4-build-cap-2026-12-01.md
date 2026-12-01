status: confirmed
decision: raise-build-job-cap-4-to-8-default-workers-3-to-4
owner_reply_date: 2026-12-01
owner_reply: Follow your recommendations. Keep going until the end of the milestone. Unblock us.
owner_reply_attribution: owner-direct
scope: phase-4-scheduler-build-cap
windows_granted: none-in-this-record

# Phase 4 build-job cap decision (2026-12-01)

## Context

The agent recommended raising the global build-job cap of the Phase 4 DAG row
scheduler from 4 to 8 on the 18-CPU host, and treating the 240s loaded target as
the real bar. The owner replied with the quoted words above. The agent reads that
as approval of that recommendation and of nothing else. The 150s idle target is
unchanged and may still be missed.

## Approved

- Total build jobs in flight: 4 to 8.
- Default worker count: 3 to 4 (the agent's recommendation under the same approval).
- Simulated, directional only, not a measurement: about 160s at cap 8 with 4
  workers and about 183s at 3 workers. The exact simulator output is recorded in
  `docs/checks.md` (158s at 4 workers, 173s at 3 workers).
- Unchanged: the 150s idle and 240s loaded targets, every row timeout, all 42
  required rows, every control, the 14 mutants plus the none control. No check is
  skipped and no consumed window is retried.

## What changes mechanically

- `CAP` and the default `WORKERS` in `scripts/check.sh` (8 and 4). No scheduling
  logic changes; weights in `checks/dag.tsv` are unchanged, so two weight-4 rows
  may now overlap and three never do.
- The approval field `max_build_jobs` and the proposal field `maximum_build_jobs`
  in `scripts/phase4-runtime.sh` are now 8. Any older approval record carrying 4
  no longer matches, so the candidate must be re-frozen and re-proposed.
- This is not described as a measured improvement.

## Not covered

This record grants NO run window. The local required-lane window, the throughput
window and the hosted window are recorded separately, and each still needs its own
one-line yes bound to the exact frozen candidate. G5 amendments are untouched.

## Supersedes

Only the cap and default-worker numbers of the Q1 item in
`phase4-owner-batch-2026-12-01.md`. That record is not edited.
