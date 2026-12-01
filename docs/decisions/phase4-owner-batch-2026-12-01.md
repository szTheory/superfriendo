status: confirmed
decision: approve-batch-q1-q3-q4-q5
owner_reply_date: 2026-12-01
owner_reply: okay follow ur recs plz i dont want to get caught up in red tape here we need tp finsih this milestone effectively efficiently without being artificially handicapped by ceremony
owner_reply_attribution: owner-direct
scope: phase-4-unblock-batch
windows_granted: none-in-this-record

# Phase 4 owner batch decision (2026-12-01)

The owner replied to the agent's gameplan with the quoted words above. The
agent reads that as approval of the four recommendations in the batch it
presented, and of nothing else. This record is the authority for those four
items; the owner's words are the only authority for it.

## Approved

**Q1: DAG row scheduler for `scripts/check.sh`.**
- Run independent rows with up to 3 workers under a global cap of 4 build jobs.
- Keep a `--workers 1` mode whose output is byte-identical to the current serial
  behaviour.
- Keep all 42 required rows, every control, the 14 mutants plus the none
  control, every per-row timeout, and the 150s idle / 240s loaded targets.
- Dependents of a failed producer are blocked, never skipped silently.
- Expected result, stated up front: the simulation gives 207-222s at 3-4
  workers. The 150s idle target is likely still missed and the 240s loaded
  target is likely met. These are simulated figures, not measurements.
- Also approved: labelled, non-qualifying scratch runs of real rows to validate
  the scheduler. They do not consume a window and do not count as lane evidence.

**Q3: GitHub route.** Use the locally authenticated `gh`/git (account
`szTheory`) to create the private repository `szTheory/xkq`, within the existing
G5 scope (private, source and full history, recurring-trigger exposure
accepted). Order is fixed: create the repository, disable Actions, read the
setting back, and only then push `main` (no tags), after a clean
`checks/check-rights.sh --history` on the exact payload.

**Q4: RUN-05.** One focused local WASI replay re-run that retains its evidence
outside `build/check`. No other window is granted by this item.

**Q5: Phase 5 preparation.** Read-only, scratch-only: PPU-03 source reading and
draft gap tables in the scratchpad. Nothing is committed into libfuturo and no
Phase 5 requirement is marked done. Phase 5 stays dependent on Phase 4 closing.

## Not covered

Each of these still needs a one-line owner yes bound to the exact frozen
candidate, because the repository checks the binding mechanically:

- the one local required-lane window;
- any throughput window for PRF-10 on the final candidate;
- the hosted run window;
- any G5 amendment (hosted step cap, workflow SHA, authority fields).

Nothing here changes the 150s/240s targets, any row timeout, the four-build-job
ceiling, or the no-retry rule for a consumed window.

## Gates left open and untouched

G6, G7, G8, G9, G10 and G11 remain open. This record resolves none of them.
