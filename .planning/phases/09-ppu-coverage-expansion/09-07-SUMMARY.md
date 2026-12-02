---
phase: 09-ppu-coverage-expansion
plan: "07"
subsystem: checks
tags: [prism-pad, inventory, replay, controls, consumer-stamp, claim]
requires: ["09-06"]
provides:
  - checks/prism-build.sh (prism-expected and prism-build rows)
  - checks/prism-replay.sh (prism-replay row)
  - scripts/lib/consumer-stamp.sh (consumer_ensure, tree-hash keyed shared consumer build)
  - claims/owner-local/scenario-prism-pad-001.claim
affects: [09-08]
key-files:
  created:
    - checks/prism-build.sh
    - checks/prism-replay.sh
    - scripts/lib/consumer-stamp.sh
    - claims/owner-local/scenario-prism-pad-001.claim
  modified:
    - checks/scenario-replay.sh
    - checks/inventory.tsv
    - checks/inventory.ids
    - checks/dag.tsv
    - docs/checks.md
decisions:
  - "prism-build maps the shared model script's scenario.expected-stale line to its own prism.expected-stale reason so each row's control token is distinct."
  - "prism.stamp-stale uses real tree hashes of a temp git copy of one consumer source file before and after a one-byte change, then asserts both polarities of consumer_ensure through CONSUMER_STAMP_TREE_OVERRIDE."
metrics:
  tasks: 3
  files: 9
status: complete
actuals:
  tasks: 3
  commits: 3
commits: 3
plan_head_before: 7a68a78b319f943b0872957e9dde178c36bfae8a
plan_head_after: c35f6f7af53bf548e8aa89c92e9db1cb5c957121
---

# Phase 9 Plan 07: Prism Pad check rows, shared consumer build and claim Summary

Three controlled inventory rows for the Prism Pad scenario (model check, pinned reproducible build, four-recording L4 replay), a tree-hash keyed consumer build shared with the Frog Hop replay, documentation, and a narrow owner-local claim that is not citable without a passing prism-replay in the same run.

## Commits

- 35a8636 feat(09-07): prism-expected and prism-build check rows with controls
- 3a196d2 feat(09-07): prism-replay row, shared consumer build keyed by tree hash
- c35f6f7 docs(09-07): Phase 9 scenario rows section and Prism Pad owner-local claim

## Rows added

| id | lane | rung | timeout_s | control token | dag |
|----|------|------|-----------|---------------|-----|
| prism-expected | scheduled | L0 | 60 | prism.expected-stale | weight 4, no deps |
| prism-build | owner-local | L0 | 300 | prism.control-detected | weight 4, no deps |
| prism-replay | owner-local | L4 | 300 | prism.replay-control-detected | weight 4, after scenario-replay |

## Control results

- prism-expected --control: `prism.expected-stale` caught, exit 1.
- prism-build --control: wrong-rom-pin (prism.rom-hash), bad-checksum (prism.header), stale-expectation (prism.expected-stale), foreign-assembler (cc65.binary-mismatch), identity-record-edited (prism.identity); ends `prism.control-detected`, exit 1.
- prism-replay --control: wrong-wram (prism.wram-wrong), wrong-pixel in each of wm, hd, m7 (prism.pixel-wrong), dropped-input on hd (prism.input-dropped), bad-wram-field x4 (prism.expect-refused), no-semantic-assertion (prism.verdict-guard), changed-rom (prism.content), stale-stamp (prism.stamp-stale, both polarities); ends `prism.replay-control-detected`, exit 1.
- scenario-replay --control (Frog Hop, after the shared-build edit): all six controls caught, exit 1.

## Replay results and owner-local timing

prism-replay: short 27/27, wm 59/59, hd 40/40, m7 50/50 assertions held; second m7 run digests equal; end=100000000 accepted, end=100000001 refused `recording.limit`; 65-assert expectation refused `expect.syntax`. Counts of the claim statement: 68 hand-derived pixels (32 + 13 + 23).

Wall times on the owner machine (single local runs, not hosted): prism-build 3.0 s, prism-build --control 6.4 s, prism-replay 17.4 s, prism-replay --control 15.9 s, scenario-replay 12.9 s, scenario-replay --control 24.8 s. Combined owner-local replay time for the two scenario replay rows without controls was about 30 s.

Frog Hop digests: a direct `xkq-replay` run of full.xkqr before (build-relocate run) and after (consumer_ensure rebuild) the edit produced byte-identical digest.progress, digest.video and digest.audio lines. A second `scenario-replay` call did not rewrite `consumer-build.log` (the consumer was not rebuilt).

## Other checks run

claim-lint, inventory-lint, bash32-compat, check-names, check-rights --history (clean, 617 files, 1468 blobs), check-ledger (clean, 48 rows), scripts/tests/lane-accounting.sh (all cases ok), `claim-check.sh --claims-dir claims/owner-local` with a synthetic passing results file (accepted) and an empty one (`claim.evidence-not-passed`, as intended). All `scripts/check.sh` style output directories used (`build/check-09-07`) were deleted.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] docs/checks.md has no Frog Hop sections to follow**
- **Found during:** Task 3
- **Issue:** The plan says to add the section after the Frog Hop sections; no scenario text exists in docs/checks.md.
- **Fix:** Appended "Phase 9 scenario rows" at the end of the file.
- **Files modified:** docs/checks.md
- **Commit:** c35f6f7

**2. [Rule 3 - Blocking] Shared model script emits scenario.expected-stale**
- **Found during:** Task 1
- **Issue:** `scripts/prism-expected.sh` prints `scenario.expected-stale`, but the row's control token is `prism.expected-stale`.
- **Fix:** `checks/prism-build.sh` and `checks/prism-replay.sh` translate that line to the prism reason (script of 09-05 untouched).
- **Commit:** 35a8636

Otherwise the plan was executed as written. The `--workers N` ordering note is recorded in the dag row and docs/checks.md. TDD RED for the new scripts was the absent script (rows registered together with the script in one commit); the runner filter was not used.

## Known Stubs

None.

## Threat Flags

None. T-09-13 and T-09-14 mitigations are the controls above (including `prism.stamp-stale`); absent pinned cc65 exits 2.

## Not run (by authority)

No push, tag, hosted run, throughput window, WASM window, libfuturo work or G6/G7/G10/G11 item. No run id is recorded in the claim; 09-08 supplies it.

## Self-Check: PASSED

Created files exist (checks/prism-build.sh, checks/prism-replay.sh, scripts/lib/consumer-stamp.sh, claims/owner-local/scenario-prism-pad-001.claim); commits 35a8636, 3a196d2, c35f6f7 are ancestors of HEAD.
