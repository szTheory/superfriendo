# Phase 10 Verifier Brief: fresh-context independent verification of Phases 8 and 9

Handed by the orchestrator to ONE fresh-context verifier agent after plan 10-04. The verifier is NOT given this file's directory, any plan, any
`10-*` file, or any file listed in the exclusion list. This file is the only briefing.

## Header

| Item | Value |
|------|-------|
| Frozen candidate Y | `cfb58c44faf24ff8b671c60590c91dca97b1e862` (short `cfb58c4`; its parent X is `7c9ba92`, the required-lane candidate; Y differs from X by `docs/checks.md` only) |
| Clone (single-commit export of Y) | `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.OgFZrG/clone` (one commit, `b3d6d0f frozen candidate export`, no remote) |
| Withheld bundle (OPEN ONLY AFTER PART A IS WRITTEN) | `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify.OgFZrG/withheld` (67 files, relative paths preserved) |
| Main tree (the one place you may write, one file) | `/Users/jon/projects/superfriendo`, file `.planning/phases/10-evidence-hardening/10-INDEPENDENT-VERIFICATION.md` |
| cc65 pin in the clone | `/bin/bash scripts/cc65-toolchain.sh --verify` run inside the clone: exit 0, `cc65 pin verified: <clone>/.tools/cc65-2.19`. The pinned prefix was copied from the main tree's git-ignored `.tools`; no new pin, no download. Owner-local rows may therefore be reproduced in the clone. |
| Independence | **Independence here means context freshness only.** Same model family, same repository conventions, same checkers. You have not read the plans or the earlier reports, which is the whole difference. It is not an independent organisation, tool or hardware check. |
| Earlier findings | The frozen commit ALREADY CONTAINS fixes for earlier findings (at least the mode 7 negative-fractional floor case and its mutant). You are not asked to rediscover them; you are asked to find what remains, including whether those fixes are sound. |

### Exclusion list (recorded)

Removed from the export and moved to the withheld bundle (`.planning/sessions/` did not exist in Y): `.planning/phases/08-*`, `.planning/phases/09-*`,
`.planning/phases/10-*`, `.planning/STATE.md`, `.planning/state.json`, `.planning/milestones/`, `.planning/m1-MILESTONE-AUDIT.md`,
`.planning/m2-MILESTONE-AUDIT.md`, `.planning/sessions/`, `.planning/debug/`, `.planning/quick/`, `.planning/todos/`, `.planning/WINDOWS.md`.
Kept on purpose: `.planning/phases/01-*` to `07-*` (`checks/language-record.sh` reads the Phase 1 language decision), `.planning/ROADMAP.md`,
`.planning/REQUIREMENTS.md`, `.planning/PROJECT.md`, `AGENTS.md`, `docs/`, `claims/`, `.claude/`.

### Clone assertions (output recorded 2026-12-02)

```
excluded-present-count=0 (0 means all absent)       # every excluded path absent
find .planning/phases -maxdepth 1 ( -name '08-*' -o -name '09-*' -o -name '10-*' )   -> prints nothing
ls .planning/STATE.md -> No such file or directory
present: .planning/phases/01-*, .planning/phases/07-*, .planning/ROADMAP.md, .planning/REQUIREMENTS.md, .planning/PROJECT.md,
         claims, docs, checks, c, consumer, tests, AGENTS.md          # no MISSING line
.planning/phases lists only 01 through 07
git -C clone log --oneline | wc -l -> 1
git status --porcelain in the clone after the cc65 copy -> 0 lines (.tools is git-ignored)
cc65-toolchain.sh --verify -> exit 0
```

### Residual mentions of withheld material in the clone, classified

Not scrubbed (tracked history files outside the exclusion list still mention them; the verifier is told, per 10-DISCUSS-C). Searched: report names
(`08-VERIFICATION`, `09-VERIFICATION`, `09-ADVERSARIAL`, `10-*`), the directory names `phases/08-`, `phases/09-`, `phases/10-`, `sys-m7-floor-trunc`, and the labels W1 and W2.

| Where | What it says | Class |
|-------|--------------|-------|
| `.planning/ROADMAP.md` lines 32, 33, 351, 364, 466, 467 | Phase 8 and 9 goals, status and pointers to `08-VERIFICATION.md`, `09-VERIFICATION.md`, "two non-blocking warnings" | kept: goals and success criteria are the verification target; the pointers name files you do not have (do not infer their content) |
| `.planning/REQUIREMENTS.md` lines 211, 212 | HRD-01 and PPU-04 completion rows; PPU-04 names "Warnings W1 (negative fractional mode 7 position unpinned) and W2 (half-colour rule MR-C1 may differ from hardware)" | kept (requirement rows are needed) but it is a LEAK of the two earlier findings; recorded so Part A does not claim them as independent discoveries |
| `.planning/PROJECT.md` lines 56, 57 | Phase 8 and 9 complete lines naming the verification files and "two non-blocking warnings" | kept, same caveat |
| `checks/mutants.tsv` lines 305, 316 and the `sys-m7-floor-trunc` row; `docs/claims-report.md` lines 190, 236; `claims/ppu-model-001.claim` line 28; `claims/owner-local/scenario-prism-pad-001.claim` line 12 | the floor case/mutant and its not_tested line | kept: facts about the artefact under test (the mutant row, the case, the not_tested wording) |
| `tests/core/ppu_cases_m7.h` line 529 | comment "Phase 9 verification gap W1" | kept, comment in test source; names the earlier finding W1 |
| `checks/spc700-vectors-full.sh` line 3, `checks/core-mutants.sh` line 21, `checks/mutants.tsv` line 147, `tests/apu/*.c`, `tests/core/core_tests.c` line 4867, `docs/checks.md` lines 563 and 864, `docs/decisions/phase2-deviations.md` line 33 | "Phase 7 gap closure W1/W2/W3": a DIFFERENT, earlier W1/W2 (Phase 7 audit gaps) | kept: unrelated Phase 7 labels |
| `docs/decisions/approval-rule-and-phase10-12-2026-12-02.md`, `docs/decisions/phase2-deviations.md` DEV2-M6, `checks/lane-budget.tsv` 10-* rows, `checks/claims-report.sh` header, `docs/checks.md` Phase 10 sections | Phase 10 approvals, DEV2-M6 and notes of the new work | kept: they are the rule and records of the work you are attacking |
| commit subjects | not applicable: the clone has one commit; the main tree history ("close W1" and similar) is not given to you | n/a |

## Method

Goal-backward, in the shape of `.planning/phases/07-audio-subsystem/07-INDEPENDENT-VERIFICATION.md` (present in the clone): start from the Phase 8
and 9 goals and success criteria below and ask what must be true, then look for the weakest evidence of each. A passing check is not a finding;
a claim whose check could not fail, or whose wording exceeds its evidence, is.

All commands run inside the clone with `/bin/bash` (never plain `bash`), long ones in the background (AGENTS.md: the machine is shared). Read
`AGENTS.md` first. Work in the clone only; the single output file is the one write in the main tree.

## What to verify

**Phase 8 (Hardening Slice).** Goal and success criteria are in `.planning/ROADMAP.md` (Phase 8 section, about line 340): (1) a scheduled row
(`spc700-vectors-full`) runs all 256,000 pinned spc700 tests against `c/apu/spc700.c`, with a control the 2,048 sample misses; (2) a retained
scheduled-lane log with a short summary in docs; (3) lane-budget rows with measured times; (4) native-vs-WASM scenario replay executed and compared or stopped at an
owner window. Requirement HRD-01 (`.planning/REQUIREMENTS.md`, row about line 211).

**Phase 9 (PPU Coverage Expansion).** ROADMAP Phase 9 section (about line 355): a second original scenario ("Prism Pad", built with the pinned cc65) exercises windows,
colour math, mode 7 and line-boundary HDMA effects on the modelled PPU (sub-scanline timing not tested) with hand-derived expectations, negative controls, mutants and
honest not-tested lines. Success criteria: original assets only with ledger rows and rights checks; hand-derived results asserted semantically each with a negative
control; new PPU code has registered mutants each killed by a case; claims state profile, rung and not-tested lines and make no hardware, accuracy or compatibility claim.
Requirement PPU-04 (REQUIREMENTS row about line 212).

**Phase 10 new work (attack it too).** Requirements HRD-02 (parser fuzzing, `checks/fuzz-parsers.sh`, `tests/fuzz/xkq_fuzz.c`), HRD-03 (generated `docs/claims-report.md`, `checks/claims-report.sh`),
HRD-04 (12 new mutants, `ppu.m7-floor-neg`, `ppu.forceblank-bright`, 4 re-derived rows; DEV2-M6 in `docs/decisions/phase2-deviations.md`; mutant count 77 plus `none`), HRD-05 (this verification; `claims/RUNGS.md` and the L4 row in `.planning/PROJECT.md`).

Primary material: the claim files `claims/*.claim` and `claims/owner-local/*.claim`, `claims/RUNGS.md`, `docs/claims-report.md`, `checks/inventory.tsv`, `checks/mutants.tsv`,
`docs/checks.md` (lane windows, including "Phase 10 local lane windows"), `docs/decisions/`, `fixtures/`, `tools/scenario-model.c`.

## Runnable checks (in the clone)

Without cc65: `/bin/bash checks/core-tests.sh`; `/bin/bash checks/core-mutants.sh --preflight` and the full `checks/core-mutants.sh` (about 1 to 2 minutes, expect
`77 mutant(s) each detected by exactly its declared cases`); `/bin/bash checks/claim-lint.sh`; `/bin/bash checks/inventory-lint.sh`; `/bin/bash checks/bash32-compat.sh`;
`/bin/bash checks/check-rights.sh --history` (single-commit caveat: it scans one commit, so it is NOT an independent review of history; the full history scan ran once in the main tree and
reported `RIGHTS clean files=643 blobs=1521`); `/bin/bash checks/claims-report.sh --check` and `--control`; `/bin/bash checks/fuzz-parsers.sh` (standalone, about 20 s) and `--control` (expect exit 1 and
last line `FAIL-REASON: fuzz.planted-oob`); `/bin/bash checks/claim-check.sh` against a results file only if you build one in the clone.
With the verified cc65 (owner-local, standing approval covers the local owner-local lane): `/bin/bash checks/prism-build.sh`, `checks/prism-replay.sh`, `checks/scenario-build.sh`,
`checks/scenario-replay.sh` and their `--control` modes, individually. Do NOT run `scripts/check.sh` in any lane.

## Attack list (the weakest claims)

1. Mode 7 negative-fractional-position rounding: does `ppu.m7-floor-neg` use a non-integer negative position, and does `sys-m7-floor-trunc` (and the four earlier `sys-m7-*` rows now carrying the case) die by exactly its declared set? Re-derive the expected value by hand.
2. Half-colour math with a fixed-colour operand: a model choice against hardware. Is the not_tested line prominent in `ppu-model-001` and the Prism Pad claim, and does anything cite the Prism Pad pixels as accuracy?
3. Circular hand derivation: Prism Pad pixels and Frog Hop WRAM values derive from `tools/scenario-model.c`, independent of the core only. Change a model rule and check both sides diverge; say what the pixel files really prove.
4. Wording that says mid-line or mid-scanline without the line-boundary qualifier (claims, docs, source comments, fixtures).
5. The DAA 0x99 to 0x9A survivor of the full 256,000-test set: verify the equivalence argument against the spc700 DAA semantics; do not accept it.
6. The Phase 8 WASM window (one window consumed on `3c063a6`): you cannot re-run WASI; record "evidence read, not reproduced" and say what in the clone supports or fails to support the claim.
7. Lane evidence cited from git-ignored `build/evidence`: verify any cited number against logs if present, else write "not verifiable from the clone".
8. Housekeeping drift among ROADMAP, REQUIREMENTS and PROJECT for Phases 8 and 9 (STATE.md is withheld): compare their statements with the evidence on disk.
9. HRD-02 reach gate and control: do the plants reach their code, does the allowlist drift preflight fail closed, can the control pass for the wrong reason?
10. HRD-03: can a not_tested line, a rung or a claim change without `claims-report --check` failing (try the coverage pass, not only the diff)? Does the report overstate (it lists claims; it validates nothing)?
11. HRD-04: are any of the 12 new mutants equivalent or declared with a set that is accidentally wide or narrow; is the DEV2-M6 count and its measured record consistent with `docs/checks.md`?

## Mandate

- Write at least 15 to 20 OWN mutants of `c/core/sys.c` over the window, colour-math and mode 7 code, and at least three on Phase 8 and 9 scheduled-row code (for example `checks/spc700-vectors-full.sh`, `checks/prism-replay.sh`, `checks/fuzz-parsers.sh`). Apply each to a temp copy inside the clone (never edit the clone's tracked file in place without restoring it), run the cases that should kill it, and list which survived.
- Write own wrong-expectation probes: flip an expected pixel or WRAM value (Prism Pad `.expect` files, Frog Hop expectations, core case expectations) and confirm the check fails.
- Attack the new Phase 10 work with at least one probe each: the new mutants' declared sets, the claims report and its control, the fuzz control and the reach gate.
- Persist probe lists, commands and log excerpts IN the output file, not only in the scratch directory.

## Forbidden

Committing; editing source or anything in the main tree except the one output file; running any lane (`scripts/check.sh`) in the main tree or the clone (lane evidence is read from `docs/checks.md` and logs, not reproduced); hosted
runs; WASM or WASI runs; throughput windows; fetching third-party material; touching sibling repositories (for example `/Users/jon/projects/libfuturo`); installing any toolchain or package. Long commands run in the background.

## Output

Exactly one file: `.planning/phases/10-evidence-hardening/10-INDEPENDENT-VERIFICATION.md` in the main tree, covering Phase 8 and Phase 9 in one session (two sections), written as:

- **Part A**: findings from the clone alone, written to disk BEFORE the withheld directory is opened.
- **Part B**: after Part A is written, open the withheld bundle and compare with the earlier reports: findings it confirms, contradicts, or adds; never edit Part A afterwards.

Shape (as in `07-INDEPENDENT-VERIFICATION.md`): Method, Verdict, Checks run, Success criteria, Requirements, Specific questions, Gaps with severity B (blocker), W (warning) or I (info), file:line evidence and a fix per gap, Recommended actions.
State plainly that independence is context freshness only, that the clone is a single commit (history checks are not independent), and which items are "read, not reproduced".
