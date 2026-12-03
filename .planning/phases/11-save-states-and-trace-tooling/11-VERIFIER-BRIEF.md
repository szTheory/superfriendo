# Phase 11 Verifier Brief: fresh-context independent verification of Phase 11 (STA-01, DBG-01)

Handed by the orchestrator to ONE fresh-context verifier agent (a gsd-verifier) after plan 11-08. The verifier is NOT given this file's directory, any plan, any
`11-*`, `10-*`, `09-*` or `08-*` planning file, or any file listed in the exclusion list. This file is the only briefing.

## Header

| Item | Value |
|------|-------|
| Frozen candidate Y | `ea2504ba3d39a5f8b9ef8b68fb46f7bb96e8bac8` (short `ea2504b`; its parent X is `ee6314c`, the required-lane candidate that holds the lane-budget row; Y differs from X by `docs/checks.md` only, the lane record) |
| Clone (single-commit export of Y) | `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.ayO1OV/clone` (one commit, `6c65b09 frozen candidate export`, no remote) |
| Withheld bundle (OPEN ONLY AFTER PART A IS WRITTEN) | `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.ayO1OV/withheld` (96 files, relative paths preserved: the phases 08 to 11 planning directories, STATE, state.json, the milestone snapshots and audits, WINDOWS) |
| Main tree (the one place you may write, one file) | `/Users/jon/projects/superfriendo`, file `.planning/phases/11-save-states-and-trace-tooling/11-INDEPENDENT-VERIFICATION.md` |
| cc65 pin in the clone | `/bin/bash scripts/cc65-toolchain.sh --verify` run inside the clone: exit 0, `cc65 pin verified: <clone>/.tools/cc65-2.19`. Copied from the main tree's git-ignored `.tools`; no new pin, no download. Phase 11 itself needs no cc65 (owner-local rows are not in scope). The copied wasi-sdk was REMOVED from the clone: there is no WASM toolchain there on purpose. |
| Independence | **Independence here means context freshness only.** Same model family, same repository conventions, same checkers. You have not read the plans, the discussion memos or the earlier reports, which is the whole difference. It is not an independent organisation, tool or hardware check. |
| History | The clone is ONE commit: history-based checks (`check-rights --history`) scan one commit and are not an independent review of history. |

### Exclusion list (recorded)

Removed from the export and moved to the withheld bundle: `.planning/phases/08-*`, `.planning/phases/09-*`, `.planning/phases/10-*`, `.planning/phases/11-*`
(the Phase 11 plans, summaries, context, discuss, adversarial and handoff files), `.planning/STATE.md`, `.planning/state.json`, `.planning/milestones/`,
`.planning/m1-MILESTONE-AUDIT.md`, `.planning/m2-MILESTONE-AUDIT.md`, `.planning/sessions/`, `.planning/debug/`, `.planning/quick/`, `.planning/todos/`, `.planning/WINDOWS.md`
(`.planning/sessions/` did not exist in Y). Kept on purpose: `.planning/phases/01-*` to `07-*`, `.planning/ROADMAP.md`, `.planning/REQUIREMENTS.md`, `.planning/PROJECT.md`,
`.planning/research/`, `.planning/bootstrap/`, `AGENTS.md`, `docs/`, `claims/`, `.claude/`.

### Clone assertions (output recorded 2026-12-03)

```
excluded-present-count=0 (0 means every excluded path is absent)
present: .planning/phases/01-executable-foundations-and-language-tracer, .planning/phases/07-audio-subsystem, .planning/ROADMAP.md,
         .planning/REQUIREMENTS.md, .planning/PROJECT.md, claims, docs, checks, c, consumer, tests, AGENTS.md,
         claims/state-snapshot-001.claim, claims/debug-trace-001.claim, scripts/wasm-window-ask.sh      # no MISSING line
ls .planning/phases -> 01 through 07 only
git -C clone log --oneline | wc -l -> 1
git status --porcelain in the clone after the cc65 copy and the wasi-sdk removal -> 0 lines (.tools is git-ignored)
cc65-toolchain.sh --verify -> exit 0
```

### Residual mentions of withheld material in the clone, classified

Not scrubbed (tracked files outside the exclusion list still name them; you are told, so Part A does not count them as independent discoveries). Searched with
`grep -rIn -E "(08|09|10|11)-(VERIFICATION|ADVERSARIAL|INDEPENDENT-VERIFICATION|VERIFIER|CONTEXT|DISCUSS|HANDOFF|0[0-9]-(PLAN|SUMMARY))|phases/(08|09|10|11)-|ADVERSARIAL"`: 50 hits.

| Where | What it says | Class |
|-------|--------------|-------|
| `.planning/ROADMAP.md` (30 hits: lines 32, 33, 351, 364 to 374, 388 to 392, 403 to 414, 483 to 485) | Phase 8 to 11 goals, plan lists and pointers to withheld files | kept: the Phase 11 goal and criteria are the verification target; the pointers name files you do not have (do not infer their content) |
| `.planning/REQUIREMENTS.md` 212 to 217, `.planning/PROJECT.md` 56 to 58 | completion rows of Phases 8 to 10 naming their verification files and "warnings" | kept (requirement rows are needed); a leak of earlier findings, recorded |
| `checks/mutants.tsv` 201, 388; `tests/core/snap_cases.h` 576; `tests/core/ppu_cases_math.h` 17, 151; `checks/claims-report.sh` 2; `checks/lane-budget.tsv` 36, 42; `docs/decisions/phase2-deviations.md` 38 | comments citing a withheld context or adversarial item by id | kept: facts about the artefact under test; the cited files are not given (`mutants.tsv:388` and `snap_cases.h:576` say a deleted loop is a wrong-reason mutant and that stream equality is the real guard) |
| `docs/checks.md` 1070, 1078, 1189 | Phase 10 findings declared rather than fixed, a lane record, the `pins_emx` refusal reason | kept: records of the work you are attacking |
| `docs/checks.md` Phase 11 sections (1080 to the end) | the design as built, measured numbers and declared limits of plans 11-01 to 11-08 | kept: this is the primary description of what Phase 11 claims; read it critically, it is the author's own account |
| `.planning/phases/02-*/discuss-research/BRIEF.md` 20 | unrelated (research prompt) | kept |
| commit subjects | not applicable: the clone has one commit | n/a |

## Method

Goal-backward, in the shape of `.planning/phases/07-audio-subsystem/07-INDEPENDENT-VERIFICATION.md` (present in the clone): start from the Phase 11 goal and success
criteria below, ask what must be true, and look for the weakest evidence of each. A passing check is not a finding; a check that could not fail, a claim whose wording exceeds
its evidence, or a number that is not what a log says, is. All commands run inside the clone with `/bin/bash` (never plain `bash`), long ones in the background (AGENTS.md: the machine
is shared). Read `AGENTS.md` first. Work in the clone only; the single output file is the one write in the main tree.

## What to verify

**Phase 11 (Save States and Trace Tooling), from `.planning/ROADMAP.md` (Phase 11 section, about line 394).**
Goal: a deterministic, versioned snapshot and a trace/diff tool exist for the modelled machine, native and WASI. Success criteria:
1. A versioned snapshot format round-trips: snapshot + replay of the remainder equals straight-through replay, natively and under WASI (any WASM run needs its own owner window with the exact hash).
2. Trace and diff tooling reports the first divergence between two runs with a negative control.
3. Claims state profile, rung and not_tested lines; no hardware claim.

Requirements (`.planning/REQUIREMENTS.md`, rows STA-01 and DBG-01, plus the v1 text near lines 101 and 102): **STA-01** is narrowed to a deterministic versioned snapshot of the S0 machine that round-trips natively
(snapshot at a chunk boundary plus replay of the remainder equals straight-through); the WASI half needs its own owner window; rewind, UI and L0 snapshots are deferred. **DBG-01** is narrowed to a deterministic trace
plus a diff tool that reports the first divergence with a negative control; an interactive debugger is deferred. Both rows are deliberately still Pending in the requirements file: they flip only when the phase closes after
your verification. The WASM window is NOT approved and nothing WASM may be run; the WASI half is prepared (`checks/wasm-replay.sh --snapshot-selftest`) and stops at an owner gate. Judge it as "prepared, not reproduced".

Where the work is (all in the clone): snapshot core `c/core/snap.inc` (header, CRC-32C, range table, validation, staged commit; 735 lines), facade `c/facade/facade.c` and `include/xkq/xkq.h` (`xkq_snapshot`, `xkq_restore`,
`xkq_trace_count`, `xkq_trace_read`), core trace read in `c/core/sys.c`, runner snapshot and resume in `consumer/replay.c` (about lines 1537 to 1900 and 2735 to 2800), the trace writer in `consumer/trace.h`, the diff tool
`consumer/trace_diff.c`, cases `tests/core/snap_cases.h` and `tests/core/core_tests.c`, contract cases `consumer/tests/contract.c`, rows `checks/snapshot-roundtrip.sh`, `checks/trace-determinism.sh`, `checks/trace-diff.sh`
(with `checks/trace-diff-mutants.tsv`), the mutant table `checks/mutants.tsv` (91 mutants, `EXPECT_MUTANTS` in `checks/core-mutants.sh`), fuzz `tests/fuzz/xkq_fuzz.c` and `checks/fuzz-parsers.sh`, claims
`claims/state-snapshot-001.claim` and `claims/debug-trace-001.claim` with `claims/RUNGS.md` and `docs/claims-report.md`, the WASI half `checks/wasm-replay.sh --snapshot-selftest` and `scripts/wasm-window-ask.sh`, formats in
`docs/runner.md` and `docs/identifiers.tsv`. Primary description: the `## Phase 11 ...` sections of `docs/checks.md`.

## Runnable checks (in the clone)

`/bin/bash checks/core-tests.sh` (225 cases expected); `/bin/bash checks/core-mutants.sh --preflight` and the full `/bin/bash checks/core-mutants.sh` (about 70 s, expect `91 mutant(s) each detected by exactly its declared cases`);
`/bin/bash checks/snapshot-roundtrip.sh` and `--control`; `/bin/bash checks/trace-determinism.sh` and `--control`; `/bin/bash checks/trace-diff.sh` and `--control` (each standalone run rebuilds its own prerequisites; they end with
`SNAPSHOT-ROUNDTRIP ok`, `TRACE-DETERMINISM ok`, `TRACE-DIFF ok` and the controls with `FAIL-REASON: snapshot.roundtrip-differs`, `trace.determinism-differs`, `trace.diff-misses`);
`/bin/bash checks/claim-lint.sh`; `/bin/bash checks/inventory-lint.sh`; `/bin/bash checks/bash32-compat.sh`; `/bin/bash checks/check-names.sh`; `/bin/bash checks/facade-imports.sh`; `/bin/bash checks/check-rights.sh --history`
(single-commit caveat); `/bin/bash checks/claims-report.sh --check` and `--control`; `/bin/bash checks/claim-check.sh` (its structural sweep; the cited rows have no PASS record outside a lane run, read how it builds a results file before trusting
the CLAIM lines); `/bin/bash checks/fuzz-parsers.sh --target snapshot` (about 25 s) and `--control --target snapshot`, and `/bin/bash checks/fuzz-parsers.sh` and `--control` (expect the controls to exit 1 with `FAIL-REASON: fuzz.planted-oob`);
`/bin/bash scripts/wasm-window-ask.sh --selftest` (native, scratch repository) and, if you want to see the ask, `/bin/bash scripts/wasm-window-ask.sh` (the clone is a clean single commit, so it prints an ask for the CLONE's commit: a probe of the printer,
NOT the real ask); `/bin/bash checks/wasm-replay.sh --snapshot-selftest --plan-check` (prints the planned WASI invocations, executes nothing) and `/bin/bash checks/wasm-replay.sh --snapshot-selftest --native-rehearsal` (native only: builds the
native package, runs the native runner four times; there is no wasmtime or wasi-sdk in the clone, and it must not look for one). Do NOT run `scripts/check.sh` in any lane, any scheduled lane, `--selftest` or `--scenario-selftest` of `wasm-replay.sh`, or anything that needs a WASM tool.

## Attack list (the weak points, STA-01 and DBG-01)

1. **Range table versus every consumer.** Does a hostile value get past `xkq_restore` into DSP, DMA or PPU indexing? Write hostile snapshots yourself (a copy of a valid snapshot with one field changed AND the CRC-32C recomputed, so only the field checks stand
   between the file and the machine): DSP `v_counter`, `echo_pos`, voice address and mode fields, `snes_dma_channel`, HDMA state, input queue head and count, PPU indices, audio ring counters. Restore under ASan and then `xkq_advance`. Which field is missing from the table?
2. **Preflight versus restore drift.** The preflight (`snes_events_preflight` in `c/core/sys.c`) and the restore validator should refuse the same states. Find a state one accepts and the other refuses.
3. **A round trip that cannot fail.** A field omitted from BOTH write and read side cannot be caught by comparing serialisations. Plant such an omission (in a temp copy) and confirm which check dies (the row's `omitted-field` control claims to do this: attack it) and what the pinned `sizeof(xkq_core_sys)` plus the documented exclusion list really guard.
4. **Capture points that pass vacuously.** The four capture points (`dma20`, `mid60`, `queued1`, `after100`) each prove a property by reading the snapshot payload at offsets from `consumer/state_layout.h`. Are the offsets right, would a shifted offset still pass, and are the properties really present?
5. **Restore of a snapshot from a different content or recording.** The runner checks sidecar SHA-256 values before restore; the core checks content too. Try a snapshot of another guest, another recording, a sidecar edited to match, a sidecar from another run.
6. **CRC-only trust.** CRC-32C is accidental-damage protection. A corrupted file with a recomputed CRC must still be refused or be harmless: what does the claim and the docs say, and is it true?
7. **Resume honesty.** Runner accumulators that live outside the snapshot (derived from the restore output or stored in the sidecar), `snes_pending_frame`, the chunk grid after an instruction overshoot, `--snapshot-at` only at chunk boundaries, whole-run digests of a resumed run (never comparable). Find a resumed run whose tail differs from straight-through.
8. **Trace claims.** A step is one `xkq_advance(1)` call and not an instruction (DMA bytes, block moves, WAI, STP, a frame boundary each end a call): is that what the trace shows? The one-clock-shift expectation (an event moved one clock may not diverge in any step column but shows in the next chunk-end state hash), the cap and `ovf` behaviour (per-step overflow from the `trace_count` delta, `trace_overflow` is sticky), the equivalence of stepping to the normal run at chunk ends, and the trace state hash equalling the payload hash of a snapshot at the same chunk.
9. **Claim wording versus evidence.** No accuracy, compatibility or hardware wording; statements at most 200 bytes; scheduled rows (the fuzz rows) and WASI rows not cited; the long caveat first in `not_tested`; the audio part (the diagnostic guests send no APU traffic, so the runner comparison proves counts of an all-zero stream; audible ring content only at core level); the WASI half pending. Does any claim cite a row that did not run in the required lane, or a row whose control cannot fail?
10. **Lane evidence cited from git-ignored `build/evidence` or `build/`.** Verify any number against logs if present, else write "not verifiable from the clone". Cross-check the lane records in `docs/checks.md` (52/52, 135.42 s at load 5.11 idle, +32.6 s wall delta against B0 102.82 s, ceilings 150 s idle and 240 s loaded, the 91-mutant sweep, fuzz seconds) against what you can run, and read the budget ruling ("wall-clock delta, idle") critically: is a +40 s budget measured by wall-clock a fair reading when the attributed row sum is 48 s?
11. **Housekeeping drift** among ROADMAP, REQUIREMENTS and PROJECT for Phase 11 (STATE.md is withheld): STA-01 and DBG-01 are Pending by design; compare the rows and the roadmap plan list with the evidence on disk.
12. **The WASI half and the printer.** `checks/wasm-replay.sh --snapshot-selftest` (never run under WASM), its native rehearsal (staging, comparison and refusal logic, "not a WASM run, no portability evidence"), the claim that the plain `--plan-check` output and the other modes' key sets are unchanged (use `git`-free means: the clone is one commit; read the script and compare the old-mode functions by eye and by running `--plan-check` twice), and `scripts/wasm-window-ask.sh` (refuses a dirty tree, quotes `scripts/tree-hash.sh`, never committed with a hash): could the ask name a different tree than the one that would be run? Is anything in the unexecuted WASI path likely to break at the window (fuel, a path, a missing preopened directory, the `--package-manifest` interplay, `--workload-content-sha256` being refused together with snapshot options)?

## Mandate

- Write at least 15 to 20 OWN mutants of `c/core/snap.inc` and the restore commit and validate code (the range table checks, `snap_commit`, header and CRC handling, the staged "validate everything, then commit" order, the refusal ids), at least three of `consumer/replay.c` snapshot or trace code
  (capture at the boundary, the resume gates, the accumulator seeding, the trace writer in `consumer/trace.h`) and at least two of `consumer/trace_diff.c`. Apply each to a temp copy inside the clone (never edit a tracked file in place without restoring it), run the cases that should kill it
  (`checks/core-tests.sh` pieces, the rows above, `checks/core-mutants.sh` machinery on a private table if you wish), and list which survived and why. A survivor is a finding or an argued equivalence you re-derived, not accepted from the table.
- Write own wrong-expectation probes: flip an expected value (a hand-derived anchor in `checks/trace-determinism.sh`, a scenario expectation in `checks/trace-diff.sh`, a capture-point property in `checks/snapshot-roundtrip.sh`, a core case expectation) and confirm the check fails for the right reason.
- At least one probe each on: the new fuzz control (`--control --target snapshot`: can it pass for the wrong reason, does the reach gate hold), the two claims (`claim-lint` and `claims-report` on a widened or reworded claim; a claim citing a scheduled row), and the window-ask printer (dirty tree, untracked file, a tree-hash mismatch).
- Persist probe lists, commands and log excerpts IN the output file, not only in the scratch directory.

## Forbidden

Committing; editing source or anything in the main tree except the one output file; running any lane (`scripts/check.sh`, any `--lane`) in the main tree or the clone (lane evidence is read from `docs/checks.md` and logs, not reproduced); hosted runs; WASM or WASI runs of any kind
(no `wasmtime`, no wasi-sdk, no `wasm-replay.sh --selftest`, `--scenario-selftest` or a real `--snapshot-selftest`); throughput windows; fetching third-party material; touching sibling repositories (for example `/Users/jon/projects/libfuturo`); installing any toolchain or package. Long commands run in the background.

## Output

Exactly one file: `.planning/phases/11-save-states-and-trace-tooling/11-INDEPENDENT-VERIFICATION.md` in the main tree, written as:

- **Part A**: findings from the clone alone, written to disk BEFORE the withheld directory is opened.
- **Part B**: after Part A is written, open the withheld bundle and compare with the earlier reports and plans: findings it confirms, contradicts, or adds; never edit Part A afterwards.

Shape (as in `07-INDEPENDENT-VERIFICATION.md`): Method, Verdict, Checks run, Success criteria, Requirements, Specific questions, Gaps with severity B (blocker), W (warning) or I (info), each with file:line evidence and a fix, Recommended actions. State plainly that independence is context freshness only, that the clone is a single commit (history checks are not independent),
and which items are "read, not reproduced" (at least the WASI half, the lane timings and anything in git-ignored `build/`).
