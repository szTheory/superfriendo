---
phase: 10-evidence-hardening
plan: "02"
subsystem: parser-fuzzing
tags: [fuzz, asan, ubsan, recording-parser, rom-header, facade-load, scheduled-row]
requires: [10-01]
provides:
  - tests/fuzz/xkq_fuzz.c seeded structure-aware driver with targets rec, header, facade
  - checks/fuzz-parsers.sh (run, reach gate, control with planted defects in temp copies of shipped source)
  - scheduled row fuzz-recording-parser (promoted in place, control fuzz.planted-oob) and planned row fuzz-snapshot-parser
affects: [10-04, 10-05]
requirements-completed: [HRD-02]
key-files:
  created:
    - tests/fuzz/xkq_fuzz.c
    - checks/fuzz-parsers.sh
  modified:
    - checks/inventory.tsv
    - checks/inventory.ids
    - checks/dag.tsv
    - docs/checks.md
    - checks/lane-budget.tsv
decisions:
  - "Tracer and expansion tasks were committed together: the driver and wrapper were written whole, with all three targets, before the first commit."
  - "rec_check_content runs against the real diag-l0 bytes (driver option --content); content-hash and content-size seeds are parser-accepted and refused only by that content check."
  - "Only the planted translation unit is recompiled in the control; the driver object and the other objects come from the same clean copy."
metrics:
  tasks: 3
  commits: 2
  fuzz_default_budget: "rec 300000, header 60000, facade 8000 at seed 20261202"
status: complete
actuals:
  tokens: 60000
  tasks: 3
  commits: 2
plan_head_before: df209ca13a7b09b7e5ecf587a9f4ef9000558f07
plan_head_after: ab4dd69cac53d76d5fc8fc274480ce5a3246509f
---

# Phase 10 Plan 02: Scheduled parser fuzzing (HRD-02) Summary

An in-tree seeded C17 driver fuzzes the recording parser, the ROM header validator and facade load under direct Apple clang ASan plus UBSan, with a control that plants real defects in temp copies of shipped source and requires a sanitizer abort. A clean run proves only that the stated number of seeded inputs survived; nothing cites the row as a claim.

Note on frontmatter: `plan_head_before` is the abbreviated HEAD at plan start (df209ca) as read from `git log`; `commits` counts the two task commits (4e619f8, ab4dd69), measured with `git rev-list --count df209ca..ab4dd69`. The SUMMARY commit follows them.

## Commits (local, no push)

| Hash | Message |
|------|---------|
| 4e619f8 | test(10-02): seeded structure-aware fuzz driver and scheduled row for the recording parser, ROM header validator and facade load |
| ab4dd69 | docs(10-02): Phase 10 scheduled rows, measured standalone fuzz run, timeout 160, lane budget row 10-02 |

## Fuzz run (standalone, candidate 4e619f87cb5a0edc7b5e32675c2cef74fab2d135, seed 20261202)

| Target | Iterations | accepted / refused | outcome_digest |
|--------|-----------|--------------------|----------------|
| rec | 300,000 | 11,027 / 288,973 | 3edec295217dae22 |
| header | 60,000 | 5,615 / 54,385 | bfc58eb94df8815a |
| facade | 8,000 (l0 and s0 both accepted) | 1,058 / 6,942 | 43278b4880f8a9dc |

Total 368,000 inputs (plus an in-process replay of the first 2,000 indices per target, digest compared). Wall time 35 s for the run (load 5.98 at start) and 38 s for the control (load 10.55 at start); the pair is 73 s, inside the 90 s target. Timeout 160 s. Every allowlist id is reached or declared unreachable with a reason (three declared: `snes.header-truncated` dominated by the two size gates on both header and facade, `snes.null-content` on the facade, `snes.null-envelope`). The runner rule applied by hand (same awk as `scripts/check.sh` fail_token): control exit 1 and token `fuzz.planted-oob` equals the inventory control_reason. Determinism: three separate runs of the default seed gave identical digests.

## Control results

| Scenario | Result |
|----------|--------|
| recording plant (`if (n != want) return 1;` to `if (n == 0u) return 1;` in consumer/recording.c copy) | AddressSanitizer stack-buffer-overflow in `parse_hex`, first reached at index 20 |
| header plant (both guards of `xkq_core_snes_validate` dropped in the c/core/sys.c copy) | AddressSanitizer heap-buffer-overflow in `xkq_core_snes_validate`, first reached at index 9; the facade target hits it at index 2 |
| allowlist drop `recording.syntax` | `FUZZ-FAIL fuzz.unknown-refusal rec 20261202 4`, exit 1 |
| clean build at the same seed and budget | FUZZ-OK for all three targets |
| final token | `FAIL-REASON: fuzz.planted-oob`, exit 1 |
| each plant alone, other target | rec-plant binary: header target FUZZ-OK; header-plant binary: rec target FUZZ-OK (checked by hand) |
| control able to fail | scratch copy of the script without the first header edit: header plant did not abort, final token `fuzz.control-passed` (by hand, not in the tree) |
| `--only-index 9` | reproduces the header abort alone |

## Hand expectations on the corpus (driver `--check-corpus`, 21 seeds)

good.xkqr accepted; each bad-recordings file is refused with its own id, except three whose expectation I corrected by reading the parser: `content-hash` and `content-size` are accepted by `rec_parse` and refused only by `rec_check_content` against the diag-l0 bytes; `profile` is accepted by both (xkq-replay checks the profile afterwards). The 65-digit `content_sha256` variant is refused by the parser as `recording.content-hash`.

## Gates run

`inventory-lint`, `bash32-compat`, `check-names`, `claim-lint`, `check-ledger` and `check-rights --history` (detector controls output: `RIGHTS reviewed-false-positive-dispositions=4`, `RIGHTS clean files=639 blobs=1508`) all clean before the commits. Required lane (`scripts/lane-budget.sh --plan 10-02`, clean tree, after both commits): **PASS 48/48, 48 controls**, real 237.93 s, load1 12.86 at start, mode loaded, ceiling 240, verdict ok. Slowest rows: core-mutants 150, check-rights 49, core-tests 46, poison-differential 27, identity-determinism 26. The machine was loaded throughout (18 cores, load 9 to 13), so this is a loaded measurement only; it is 2 s under the ceiling, and the figure is dominated by core-mutants (150 s, 111 s in 10-01), which this plan did not touch. Scheduled lane estimate: 410.72 s plus 73 s, about 484 s, stated, not run.

## Deviations from Plan

- **[Tracer/expansion merged]** Tasks 1 and 2 were committed together (one commit for driver, wrapper, inventory and dag rows) because the driver and wrapper were written with all three targets and both plants before the first commit. The tracer evidence (rec target, rec plant) was produced and run first by hand.
- **[Rule 1 - corpus expectation]** The plan's expectation that each bad-recordings file is refused by the parser with its own id was wrong for `content-hash`, `content-size` and `profile`; the driver encodes the corrected expectation and the real diag-l0 content option.
- **[Rule 3 - blocking]** `build/check` moved aside to `build/check-aside-10-02` (git-ignored) because `scripts/lane-budget.sh` refuses to wipe a directory it did not create (as in 10-01).
- The stale "42 rows" paragraph near docs/checks.md line 514 was not touched (this plan's edit does not touch that paragraph); reported only.
- STATE.md and ROADMAP.md were not updated here (left to the orchestrator, as in 10-01).
- The driver file was reformatted by an external tool after the first write (941 lines); that is the committed form.

## Known Stubs

None. `fuzz-snapshot-parser` is a declared planned row (not a stub): snapshot parsing is not_tested until Phase 11.

## Threat Flags

None. The control's plants exist only in a `mktemp -d` copy; `git diff df209ca -- c consumer include` is empty.

## Not tested (honest limits)

Snapshot parser (no code until Phase 11); coverage-guided discovery (seeded mutation finds shallow and structural defects only); recording semantics beyond parse, content check and round trip; `consumer/replay.c` file I/O and CLI parsing; a WASI build of the fuzzer; the absence of defects. No hardware claim.

## Self-Check: PASSED

- 4e619f8 and ab4dd69 are ancestors of HEAD; `tests/fuzz/xkq_fuzz.c`, `checks/fuzz-parsers.sh` and this file exist.
- `git diff df209ca -- c consumer include` prints nothing.
