# Phase 10 verification inputs (requirements HRD-02, HRD-03, HRD-04, HRD-05)

A plan artifact for the phase verifier, not a verdict. Values come from run logs (`build/p10-04/`, git-ignored) and git on 2026-12-02. Every run is a single local run on a
shared machine, not hosted, not repeated, under `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md` items 2 and 3. Nothing here needs re-running.

## 1. Candidates and runs

- X = `7c9ba92` (clean tree; contains the `10-04` row of `checks/lane-budget.tsv`). Every run below ran on X.
- Y = `cfb58c44faf24ff8b671c60590c91dca97b1e862` (`cfb58c4`), the docs commit recording the windows. `git diff --name-only 7c9ba92 cfb58c4` lists only `docs/checks.md`.
- The exclusion clone was exported from Y. After Y, `docs/checks.md` was NOT changed again by this plan; the final tree differs from Y only by planning files (the verifier brief, this file,
  10-04-SUMMARY.md, STATE.md, ROADMAP.md, REQUIREMENTS.md updates), so the clone and the final tree differ by documents under `.planning/` only. Should `docs/checks.md` change after Y in a later
  plan, that difference is also documentation only, and the lane numbers in it equal the numbers in this file (checked below).
- Stale text fixed in `docs/checks.md` before Y: the sentence at about line 514 that said the required lane "stays exactly 42 rows" now says it had 42 rows when those rows were added and has 49 at Phase 10;
  the "65 mutants plus none, 66 rows" sentence at about line 956 now states the 65 history and the 77 plus `none` (78 rows) now.

| run | candidate | result | real s | 1-min load at start | slowest / notes |
|-----|-----------|--------|--------|---------------------|-----------------|
| required lane, `scripts/lane-budget.sh --plan 10-04` | X | `CHECK RESULT: PASS (49/49 required, 49 controls, lane=required) run=20261202T192617Z-61169`; `BUDGET plan=10-04 real=131.64 load1=11.37 ncpu=18 mode=loaded ceiling=240 verdict=ok` | 131.64 (user 303.62, sys 165.98) | 11.37 (loaded, since idle needs under 9) | core-mutants 79, check-rights 30, core-tests 24, checker-selftest 15, poison-differential 13 |
| core-mutants standalone | X | `core-mutants: 77 mutant(s) each detected by exactly its declared cases` | 61.65 | 15.53 | 78 rows with `none` |
| claims-report `--check` | X | 13 claim sections match a fresh generation and cover every claim file | 0.55 | 11.63 | |
| fuzz-parsers, run | X | `FUZZ-OK` rec (300000), header (60000), facade (8000), seed 20261202; the same outcome digests as plan 10-02: rec `3edec295217dae22`, header `bfc58eb94df8815a`, facade `43278b4880f8a9dc` | 18.24 (runner prints wall=19s) | 11.63 | |
| fuzz-parsers `--control` | X | exit 1, last line `FAIL-REASON: fuzz.planted-oob` | 19.82 | 9.95 | |
| claim-lint, inventory-lint, bash32-compat, check-names | X | PASS each (`NAMES ok symbols=62 header_ids=40`) | 0.12, 0.05, 0.79, 1.24 | 8.2 to 9.5 | |
| check-rights `--history` | X | `RIGHTS clean files=643 blobs=1521`, 4 reviewed false-positive dispositions | 24.20 | 9.47 | |

Target reading: the lane ran in loaded mode, so the 240 s ceiling applies and is met (131.64 s); 131.64 s is also under 150 s but the idle target is not claimed because the load was not idle. No target missed, so no critical-path
gap closure is needed; the critical path is `core-mutants` (79 s of 131.64 s, under the owner-set weight 4), then `check-rights` (30 s). Core-tests: `checks/core-tests.expected` has 201 case names in 203 lines.
Required rows: 49. Mutant table: 77 mutants plus `none`, 78 rows. Scheduled lane estimate: 410.72 s at d03540f plus the 19 s fuzz run, about 430 s (about 450 s with the control); stated, not run. These numbers equal the
"Phase 10 local lane windows" table in `docs/checks.md` and the sweep, fuzz and lane values in 10-04-SUMMARY.md.

## 2. Evidence map per requirement

**HRD-02 parser fuzzing.** Driver `tests/fuzz/xkq_fuzz.c` (seeded splitmix64, structure-aware mutators over original seeds, targets rec, header, facade); runner `checks/fuzz-parsers.sh` (run, `--control`); scheduled inventory row
`fuzz-recording-parser` (timeout 160, control `fuzz.planted-oob`). Two plants in temp copies of shipped source: recording plant (`if (n != want) return 1;` to `if (n == 0u) return 1;` in `consumer/recording.c`), AddressSanitizer stack-buffer-overflow in
`parse_hex` first reached at index 20; header plant (both size guards of `xkq_core_snes_validate` dropped in `c/core/sys.c`), heap-buffer-overflow first reached at index 9 (facade target at index 2). Allowlist control: dropping
`recording.syntax` gives `FUZZ-FAIL fuzz.unknown-refusal` at index 4. Reach gate: every allowlist id counted or declared unreachable (`snes.header-truncated`, `snes.null-content`, `snes.null-envelope`), else `fuzz.reach-gap`; refusal
literal drift fails `fuzz.allowlist-drift`. Planned row `fuzz-snapshot-parser` (lane `planned`, not run): not_tested text "snapshot parser fuzzing is not_tested until Phase 11: no snapshot parser or symbol exists yet in `include/xkq/xkq.h`; nothing runs and no claim cites the fuzz row".
No libFuzzer, no dependency, no toolchain pin.

**HRD-03 claims report.** `checks/claims-report.sh` (`--write`, `--check`, `--control`), `docs/claims-report.md` (13 claims; 11 plus 2 owner-local), required row `claims-report` (timeout 30, control `claims.report-drift`, weight 1, no dag edge because
`claim-check` is a wildcard row and an edge is `E_CYCLE`). Four control scenarios (delete a not_tested line, flip a rung: `claims.report-drift`; remove a section, add an orphan section: `claims.report-uncovered`) and one accepted untouched copy; two tokens.
The check is a drift diff plus a separate coverage pass (grep and awk over the committed report, not the generator).

**HRD-04 mutants.** DEV2-M6 in `docs/decisions/phase2-deviations.md` (77 plus `none`, ceiling 80, measured record: 65-mutant baseline 76 s at load 2.74; 77-mutant sweep 90 s at load 6.51, commit 254dd36; the plan 10-03 investigation; no automatic time
gate). Cases `ppu.m7-floor-neg` and `ppu.forceblank-bright` (`tests/core/ppu_cases_m7.h`). 12 new rows: `sys-m7-floor-trunc` (set `core=ppu.m7-floor-neg`), `sys-m7-s13-sign`, `sys-m7-clip-neg`, `sys-m7-fill-tile0`, `sys-m7-oob-low`,
`sys-hdma-repeat-bit`, `sys-hdma-init-start`, `sys-hdma-indirect-step`, `sys-hdma-mode3-length`, `sys-hdma-zero-ends`, `sys-hdma-refuse-pattern`, `sys-render-forceblank`; 4 re-derived rows that gained `ppu.m7-floor-neg`: `sys-m7-mask13`, `sys-m7-offset-clip`,
`sys-m7-oob-mode3`, `sys-m7-latch-shared`. Every declared set is in the `checks/mutants.tsv` headers ("Plan 10-01" blocks), hand-derived and committed before the sweep that first included it; no set needed correction (10-01-SUMMARY: matched on the first try;
`ppu.m7-signext` is deliberately absent from the `sys-m7-s13-sign` set, and for `sys-m7-clip-neg` only its sub-cases 2 and 3 kill, as the header explains). Equivalent shapes dropped by decision: brightness divisor /16 (kill set too wide) and brightness 0 (equivalent); row `sys-hdma-zero-ends` kept after
hand classification. Required-lane `core-mutants` and standalone sweep: 77 of 77 detected by exactly their declared cases.

**HRD-05 independent verification.** Key Decisions row "L4 means replay reproducibility only" in `.planning/PROJECT.md` (line 167) and `claims/RUNGS.md` line 30 (Note on L4). Brief and recorded clone recipe:
`.planning/phases/10-evidence-hardening/10-VERIFIER-BRIEF.md` (candidate Y, exclusion list, clone path, withheld path, cc65 verify exit 0, residual-mention classification). The verifier output file
`.planning/phases/10-evidence-hardening/10-INDEPENDENT-VERIFICATION.md` is PENDING (the orchestrator spawns a fresh-context agent after this plan); plan 10-05 triages it and closes HRD-05. Not evidence of the requirement until that file exists.

## 3. Hand-derived versus tool-derived

- Hand-derived: the `ppu.m7-floor-neg` expectations (floor(-128/256) = -1 is the backdrop, truncation gives 0), every declared mutant set (from case operands and the mutated expression, using the independent `tests/core/poweron_ref.c` for WRAM seed bytes), the reference section of the claims report used by the independent coverage pass
  (the `l0-harness-001` section was derived by hand from the claim file and the inventory), and the Prism Pad pixel files from earlier phases.
- Tool-derived: `docs/claims-report.md` itself (generated by `checks/claims-report.sh --write`), the fuzz outcome digests (repeatability only), Prism Pad and Frog Hop WRAM and report expectations generated from `tools/scenario-model.c` (independent of the core only, not of the model author).
- Hashes and digests are repeatability observations, not hardware or picture-correctness statements.

## 4. Declared limits and not_tested lines (quoted)

- Snapshot parser: "snapshot parser fuzzing is not_tested until Phase 11: no snapshot parser or symbol exists yet in `include/xkq/xkq.h`".
- Fuzz: "coverage-guided discovery (the driver is seeded and mutation based, and finds shallow and structural defects only)"; "a clean run proves only that the stated number of seeded inputs survived, and no claim cites this row"; recording semantics beyond parse, content check and round trip; `consumer/replay.c` file I/O and command-line parsing; a WASI build of the fuzzer.
- Mutants: "a mutant kill proves only that the cases detect that single-line substitution, not coverage of every expression and not a hardware claim" (DEV2-M6); `consumer/replay.c` (2483 lines, ten touched in Phase 8) and `checks/wasm-replay.sh` are guarded by controls, not by mutants; wall time is load dependent, so the lane-budget row is the time control.
- Claims report: it lists claims and validates nothing (not statements, not evidence).
- Mode 7 floor rule R-M6 and the half-colour rule are model rules pinned by a case and a mutant, `not_tested` against hardware (`claims/ppu-model-001.claim` line 28, `claims/owner-local/scenario-prism-pad-001.claim` line 12).
- Independence = context freshness only (same model family and conventions; single-commit clone so history checks are not independent; the Phase 8 WASM window cannot be reproduced by the verifier).
- No snapshot, WASM, hosted, throughput or hardware evidence was produced in Phase 10.

## 5. Open items as measured

- Required lane against targets: 131.64 s at load 11.37 (loaded mode, ceiling 240 s met; idle target not claimed). Critical path `core-mutants` 79 s, then `check-rights` 30 s. Sweep standalone 61.65 s at load 15.53.
- DEV2-M6: recorded; status accepted, the 77-mutant count and ceiling 80 in force, no time gate; the further speed levers (batch case runner, job cap above weight 4) need a decision and are not taken.
- Stale "42 rows" text: fixed before Y (see section 1), not present at Y.
- Independent verification: pending (spawn after 10-04; triage in 10-05).
- Approvals used: `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md` items 2 and 3 and the standing local-lane approval, on candidate X = `7c9ba92` (all lane, sweep and fuzz runs) and frozen Y = `cfb58c44faf24ff8b671c60590c91dca97b1e862` (the clone). The fuzz standalone row was run at X; the whole scheduled lane, `wasm-digest`, `ssts-spc700-upstream-pin`,
  `checks/wasm-replay.sh`, hosted workflows and throughput windows were NOT run.
- Unresolved gates G6, G7, G10, G11: untouched (no `docs/decisions/G-*.md` edited).

## 6. Commands for the verifier

Without cc65 (any clean checkout of X or Y): `/bin/bash checks/core-tests.sh`; `/bin/bash checks/core-mutants.sh --preflight` and `/bin/bash checks/core-mutants.sh`; `/bin/bash checks/claims-report.sh --check` and `--control`; `/bin/bash checks/fuzz-parsers.sh` and `--control`;
`/bin/bash checks/claim-lint.sh`; `/bin/bash checks/inventory-lint.sh`; `/bin/bash checks/bash32-compat.sh`; `/bin/bash checks/check-names.sh`; `/bin/bash checks/check-rights.sh --history`; `/bin/bash scripts/lane-budget.sh --plan 10-04` (the required lane, about 2 minutes, loads the machine).
Needing the pinned cc65 (owner-local lane; the clone verified the pin, exit 0): `/bin/bash checks/prism-build.sh`, `checks/prism-replay.sh`, `checks/scenario-build.sh`, `checks/scenario-replay.sh` with their `--control` modes; the scheduled `prism-build.sh --offline` and `scenario-build.sh --offline` need no cc65.
Not runnable by the verifier: the whole scheduled lane (WASM window, 84 MB fetch), `checks/wasm-replay.sh`, throughput windows.
