---
phase: 09-ppu-coverage-expansion
plan: "05"
subsystem: fixtures
tags: [prism-pad, reference-model, expectations, hand-derived-pixels, ledger]
requires: ["09-04"]
provides:
  - tools/prism-model.c (end, events, expect, trace modes)
  - scripts/prism-expected.sh (--write, --check, --selftest, --events, --end)
  - fixtures/prism-pad/expected-{short,wm,hd,m7}.expect and expected-{wm,hd,m7}-pixels.expect
affects: [09-06, 09-07]
key-files:
  created:
    - tools/prism-model.c
    - scripts/prism-expected.sh
    - fixtures/prism-pad/expected-short.expect
    - fixtures/prism-pad/expected-wm.expect
    - fixtures/prism-pad/expected-hd.expect
    - fixtures/prism-pad/expected-m7.expect
    - fixtures/prism-pad/expected-wm-pixels.expect
    - fixtures/prism-pad/expected-hd-pixels.expect
    - fixtures/prism-pad/expected-m7-pixels.expect
  modified:
    - fixtures/LEDGER.tsv
decisions:
  - "Start in stage 4 is a no-op (no re-entry); no recorded run exercises it."
metrics:
  tasks: 3
  commits: 3
  files: 10
status: complete
actuals:
  tokens: 62000
  tasks: 3
  commits: 3
plan_head_before: c76452a
plan_head_after: e17a8cf
---

# Phase 9 Plan 05: Prism Pad reference model and expectations Summary

An independent C17 model of the Prism Pad rules derives recording end clocks, input events and 27-assert WRAM state expectations for the runs short, wm, hd and m7 from `consts.inc` and `inputs.spec` only, beside three hand-derived pixel files (32, 13 and 23 asserts) whose colours are written as palette and texel arithmetic in comments.

## Commits
- 46677af: model, checker script, short expectation, ledger row, stale/unknown-run/missing-constant controls
- 0f578eb: wm, hd, m7 state expectations, `--selftest` against hand-derived traces and end states
- e17a8cf: three pixel files, pixel-shape and size checks, six ledger rows

## Verification
- `scripts/prism-expected.sh --check` passes; per-run assert totals short 27, wm 59, hd 40, m7 50 (limit 64).
- `--selftest` compares 15 trace lines and every end-state value against hand-derived numbers; negative control `WIPE_STEP = 5` makes it fail with `prism.selftest-mismatch`.
- Controls exit 1: stale state file (`scenario.expected-stale`), uppercase hex, duplicate name, duplicate pixel (`scenario.pixels-malformed`), 65 asserts and a 300-char line (`scenario.expect-too-large`). Unknown RUN and missing constant exit 2.
- `check-ledger` (45 rows), `check-names`, `claim-lint`, `inventory-lint`, `bash32-compat`, `check-rights --history` all clean. `ls fixtures/prism-pad/expected-*.expect` = 7, `grep -c '^prism-expected' fixtures/LEDGER.tsv` = 7, Frog Hop files untouched.
- End clocks: short 990000, m7 18095369; events applied wm 4, hd 6, m7 14.

## Deviations from Plan
- **[Rule 3 - Blocking] Constant table bound.** The plan said at most 96 constants; `consts.inc` has 117 lines. Raised `MAXC` to 160 (still an explicit bound, exit 1 on overflow). Commit 46677af.
- **[Process] Task 2 RED step.** The model was written with the complete stage machine in Task 1's commit (it was one coherent file), so the Task 2 selftest was green on first run rather than red. Its teeth were demonstrated with the `WIPE_STEP = 5` control instead. Hand values and model agreed on first comparison; neither side needed correcting.
- **[Probe corrected] hd stage-2 pixel probe moved from frame 9 to frame 10.** Stage 2 is entered at NMI 7, so frame 10 (after NMI 9) is the first stage-2 frame satisfying the three-frames-after-entry rule and still precedes the stage-3 entry at NMI 10. All other listed probes were re-derived from the contract and matched.
- **Assumption.** Pixel derivations assume full brightness (INIDISP $0F) as in Frog Hop; the Prism Pad game source (later plan) must set it.
- STATE.md and ROADMAP.md not updated, per orchestrator instruction.

## Known Stubs
None.

## Self-Check: PASSED
