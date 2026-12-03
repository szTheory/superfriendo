# Phase 12 Verifier Brief: fresh-context independent verification of Phase 12 (CRT-01, CRT-02)

Handed by the orchestrator to ONE fresh-context verifier agent (a gsd-verifier) after plan 12-07. The verifier is NOT given this file's directory, any plan, any
`12-*`, `11-*`, `10-*`, `09-*` or `08-*` planning file, or any file listed in the exclusion list. This file is the only briefing.

## Header

| Item | Value |
|------|-------|
| Frozen candidate Y | `915bceecf4e84efc45be01f8aee41c1c68b769cd` (short `915bcee`, subject `docs(12-07): correct the idle-ceiling margin to 21.85 s`). Its ancestors: X `0b59018` (the required-lane candidate that holds the lane-budget row and both claims, measured three times), F `b49c094` (a scheduled-script fix, `checks/fuzz-parsers.sh` only), then the two docs commits. Y differs from X by `checks/fuzz-parsers.sh` and `docs/checks.md` only. |
| Clone (single-commit export of Y) | `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify12.dRGxCZ/clone` (one commit, `729ee44 frozen candidate export`, no remote) |
| Withheld bundle (OPEN ONLY AFTER PART A IS WRITTEN) | `/private/tmp/claude-501/-Users-jon-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify12.dRGxCZ/withheld` (122 files, relative paths preserved: the phases 08 to 12 planning directories including the Phase 12 plans, summaries, context, discuss memos and adversarial pass, STATE, state.json, the milestone snapshots and audits, WINDOWS, sessions/debug/quick/todos) |
| Main tree (the one place you may write, one file) | `/Users/jon/projects/superfriendo`, file `.planning/phases/12-cartridge-and-region-breadth/12-INDEPENDENT-VERIFICATION.md` |
| cc65 pin in the clone | `/bin/bash scripts/cc65-toolchain.sh --verify` run inside the clone: exit 0, `cc65 pin verified: <clone>/.tools/cc65-2.19`. Copied from the main tree's git-ignored `.tools`; no new pin, no download. No wasi-sdk is in the clone, on purpose: there is no WASM toolchain there. |
| Independence | **Independence here means context freshness only.** Same model family, same repository conventions, same checkers. You have not read the plans, the discussion memos or the earlier reports, which is the whole difference. It is not an independent organisation, tool or hardware check. |
| History | The clone is ONE commit: history-based checks (`check-rights --history`) scan one commit (`RIGHTS clean files=599 blobs=0` in the clone) and are not an independent review of history. |

### Exclusion list (recorded)

Removed from the export and moved to the withheld bundle: `.planning/phases/08-*`, `.planning/phases/09-*`, `.planning/phases/10-*`, `.planning/phases/11-*`, `.planning/phases/12-*`,
`.planning/STATE.md`, `.planning/state.json`, `.planning/milestones/`, `.planning/m1-MILESTONE-AUDIT.md`, `.planning/m2-MILESTONE-AUDIT.md`, `.planning/sessions/`, `.planning/debug/`,
`.planning/quick/`, `.planning/todos/`, `.planning/WINDOWS.md`. Kept on purpose: `.planning/phases/01-*` to `07-*`, `.planning/ROADMAP.md`, `.planning/REQUIREMENTS.md`, `.planning/PROJECT.md`,
`.planning/research/`, `.planning/bootstrap/`, `AGENTS.md`, `docs/` (including `docs/cart-map-sources.md`, which records what three public sources say, in the author's words, and `docs/checks.md`),
`claims/`, `.claude/`, all of `c/`, `consumer/`, `tests/`, `tools/`, `checks/`, `scripts/`, `fixtures/`, `profiles/`.

### Clone assertions (output recorded 2026-12-03)

```
excluded-present-count=0 (0 means every excluded path is absent)
present, no MISSING line: .planning/phases/01-executable-foundations-and-language-tracer, .planning/phases/07-audio-subsystem, .planning/ROADMAP.md,
  .planning/REQUIREMENTS.md, .planning/PROJECT.md, claims, docs, checks, c, consumer, tests, AGENTS.md, claims/cart-hirom-001.claim, claims/cart-sram-001.claim,
  docs/cart-map-sources.md, docs/checks.md, tools/gen-cart.c, checks/mutants-hirom.tsv, checks/mutants-sram.tsv, profiles/s0-ntsc-lorom.profile,
  checks/s0-profile.sh, tools/gen-s0.c, scripts/gen-s0.sh, fixtures/s0/diag-s0.spec
ls .planning/phases -> 01 through 07 only
git -C clone log --oneline | wc -l -> 1
git status --porcelain in the clone after the cc65 copy and a first probe of the checks below -> 0 lines (.tools and build are git-ignored; build was removed before handing over)
cc65-toolchain.sh --verify -> exit 0
probes run in the clone before handover (all exit 0): check-ledger.sh (5 s), core-tests.sh (24 s, "249 cases match checks/core-tests.expected; none skipped"), s0-replay.sh (12 s),
  claim-lint, inventory-lint, bash32-compat, claims-report --check ("17 claim sections match"), refusal-twin, s0-profile, core-mutants --exclude-prefix cart.,sram. --preflight
  ("91 mutants ... excluded=24"), check-rights --history (single commit)
```

### Residual mentions of withheld material in the clone, classified

Not scrubbed (tracked files outside the exclusion list still name them; you are told, so Part A does not count them as independent discoveries). Searched with
`grep -rIn -E "(08|09|10|11|12)-(VERIFICATION|ADVERSARIAL|INDEPENDENT-VERIFICATION|VERIFIER|VERIFICATION-INPUTS|CONTEXT|DISCUSS|HANDOFF|0[0-9]-(PLAN|SUMMARY))|phases/(08|09|10|11|12)-|ADVERSARIAL"`, outside `.git` and `.tools`: 72 hits in 13 files.

| Where | What it says | Class |
|-------|--------------|-------|
| `.planning/ROADMAP.md` (42 hits) | Phase 8 to 12 goals, plan lists with one-line descriptions and pointers to withheld files; the Phase 12 section states the success criteria and that criterion 3 (PAL) is satisfied by a recorded reason | kept: the Phase 12 goal and criteria are the verification target; the pointers name files you do not have (do not infer their content) |
| `.planning/REQUIREMENTS.md` (7), `.planning/PROJECT.md` (4) | requirement rows of CRT-01, CRT-02 (Pending), REG-01 (v2, stopped) and completion rows of earlier phases naming their verification files | kept: requirement rows are needed; a leak of earlier findings, recorded |
| `tools/gen-cart.c` lines 9 and 356 | comments citing two adversarial items by id (the emitter is independent of `tools/gen-s0.c`; the alias audit rationale) | kept: facts about the artefact under test; the cited file is not given |
| `checks/lane-budget.tsv` (3), `checks/mutants.tsv` (2), `tests/core/ppu_cases_math.h` (2), `tests/core/snap_cases.h` (1), `docs/decisions/phase2-deviations.md` (1), `checks/claims-report.sh` (1) | comments citing a withheld context or adversarial item by id | kept: facts about the artefact under test |
| `docs/cart-map-sources.md` (1) | says the record exists because the guest and the table test have one author | kept: it IS the stated threat the blind derivation answers |
| `docs/checks.md` (7) | Phase 10 findings, lane records, the Phase 12 mutant-table and final-lane sections (they cite a withheld adversarial item and the standing lane approval) | kept: records of the work you are attacking. The Phase 12 sections (from `## Phase 12 mutant harness` to the end) are the primary description of what Phase 12 built; read them critically, they are the author's own account |
| `.planning/phases/02-*/discuss-research/BRIEF.md` (1) | unrelated (research prompt) | kept |
| commit subjects | not applicable: the clone has one commit | n/a |

## Method

Goal-backward, in the shape of `.planning/phases/07-audio-subsystem/07-INDEPENDENT-VERIFICATION.md` (present in the clone): start from the Phase 12 goal and success criteria below, ask what must be true,
and look for the weakest evidence of each. A passing check is not a finding; a check that could not fail, a claim whose wording exceeds its evidence, or a number that is not what a log says, is. All
commands run inside the clone with `/bin/bash` (never plain `bash`), long ones in the background (AGENTS.md: the machine is shared). Read `AGENTS.md` first. Work in the clone only; the single output file
is the one write in the main tree.

## What to verify

**Phase 12 (Cartridge and Region Breadth), from `.planning/ROADMAP.md` (Phase 12 section, about line 416).**
Goal: HiROM and battery SRAM work on original in-repo fixtures; PAL only if its timing constants have a primary source. Success criteria:
1. HiROM (map modes `$21`/`$31`, ExHiROM refused and pinned by a test; core and facade profile `s0-ntsc-hirom`, no runner, package, snapshot or WASI support) mapping proven by an original generated fixture with hand-derived expectations, controls and mutants (the mutant tables are separate and scheduled).
2. LoROM battery SRAM (core and facade profile `s0-ntsc-lorom-sram`; snapshots of SRAM carts refused) has an `xkq-sram-v1` save file, a power-cycle test with an original generated guest and wrong-size tests.
3. PAL is implemented only with a cited primary source for timing constants; otherwise the reason is recorded and PAL stops.

Requirements (`.planning/REQUIREMENTS.md`, rows CRT-01 and CRT-02): **CRT-01** is narrowed to a HiROM map-mode `$21`/`$31` profile (`s0-ntsc-hirom`, core and facade only) that maps ROM per the documented HiROM
wiring and runs an original generated guest with hand-derived expectations, controls and mutants; ExHiROM is refused and pinned by a test; no runner, package, snapshot or WASI support in this slice. **CRT-02**
is narrowed to LoROM battery SRAM (`s0-ntsc-lorom-sram`, core and facade only) with an `xkq-sram-v1` save file written and read through `xkq_sram_export`/`xkq_sram_import`, a power-cycle test with an original generated guest
and wrong-size tests; snapshots of SRAM carts are refused; no runner flags. Both are deliberately still Pending: they flip only when the phase closes after your verification.
**REG-01 (PAL) is stopped at the source gate** and stays v2. Reason (recorded; it is NOT to be re-planned or implemented): the Nintendo SNES Development Manual Book I (the only primary source available) defines the
`$213F` bit 4 NTSC/PAL flag but gives no PAL scanline count, master clock or frame rate; the 312-line frame, 1364-clock line and 21.28137 MHz clock are community statements, which does not meet the "primary source"
criterion, and no physical PAL observation is possible. Criterion 3 is satisfied by recording this. Judge the reason against `docs/cart-map-sources.md` and your own reading only if you have the manual; do not fetch anything.

**The two claims** (`claims/cart-hirom-001.claim`, `claims/cart-sram-001.claim`, rung L0, profile diagnostic-only; the rung scale is `claims/RUNGS.md`; the generated list is `docs/claims-report.md`).
They cite the required rows `core-tests`, `s0-replay` and `check-ledger` only; no mutant row, fuzz row or other scheduled row. Read them in full, including every `not_tested` line.

Where the work is (all in the clone): `c/core/bus.inc` (HiROM translation, SRAM window), `c/core/sys.c` (HiROM and LoROM validators, profile and cart block), `c/core/sram.inc` (the `xkq-sram-v1` file), `c/core/snap.inc`
(snapshot refusal for cartridge RAM), `c/facade/facade.c` and `include/xkq/xkq.h` (`xkq_create`, `xkq_load`, `XKQ_SUPPORTED_PROFILES`, `xkq_sram_export`, `xkq_sram_import`), the generator `tools/gen-cart.c` with `scripts/gen-cart.sh` and
`fixtures/s0/diag-cart.spec`, ledger rows `cart-*` in `fixtures/LEDGER.tsv`, cases `tests/core/cart_cases.h` and `tests/core/core_tests.c` (case list `checks/core-tests.expected`, cases prefixed `cart.` and `sram.`), contract cases
`consumer/tests/contract.c` wired by `checks/s0-replay.sh`, mutant tables `checks/mutants-hirom.tsv` and `checks/mutants-sram.tsv` (each eight rows plus `none`) swept by `checks/core-mutants.sh --table T --expect N --id NAME`
(the required table `checks/mutants.tsv` stays 91 plus `none` and the required sweep skips `cart.` and `sram.` with `--exclude-prefix`), fuzz `tests/fuzz/xkq_fuzz.c` and `checks/fuzz-parsers.sh`, the three-source record
`docs/cart-map-sources.md`. Primary description: the `## Phase 12 ...` sections of `docs/checks.md`.

## The two format texts you derive from (and nothing else)

1. **HiROM translation.** Derive it from the public description of the HiROM wiring and the Nintendo manual (you read the sources yourself; no source text is stored in the repository). The conventions to settle: which
   CPU addresses show ROM, which bank bits reach the ROM, what `$40-$7D` shows, what the system area and WRAM show, and what an image smaller than 4 MiB does.
2. **SRAM file.** Derive it from the format text of the subsection "Phase 12 battery SRAM" of `docs/checks.md` (file `xkq-sram-v1`: magic, version, header length, profile id, RAM size, content CRC-32C, reserved word, payload,
   trailer CRC-32C; the check values of CRC-32C are in that text; the import gate and the refusal order are described there too). That is the contract; whether the code obeys it is your question.

## Runnable checks (in the clone)

Individually, each standalone (they rebuild their own prerequisites): `/bin/bash checks/core-tests.sh` (249 cases expected, about 25 s); `/bin/bash checks/s0-replay.sh` and `--control` (about 12 s; the HiROM guest cases
`hirom-guest-pass`, `hirom-guest-fail`, `hirom-under-lorom`, `create-cart-profiles`, the eight `sram-*` cases and three expected-failure controls); `/bin/bash checks/check-ledger.sh` and `--control` (the four generated guest
images are reproducible and ledger-bound); `/bin/bash checks/s0-source.sh`; `/bin/bash checks/claim-lint.sh`; `/bin/bash checks/inventory-lint.sh`; `/bin/bash checks/bash32-compat.sh`; `/bin/bash checks/check-names.sh`;
`/bin/bash checks/check-rights.sh --history` (single-commit caveat); `/bin/bash checks/claims-report.sh --check` and `--control`; `/bin/bash checks/claim-check.sh` (structural sweep; the cited rows have no PASS record outside
a lane run, so read how it builds a results file before trusting the CLAIM lines); `/bin/bash checks/refusal-twin.sh`; `/bin/bash checks/s0-profile.sh`;
`/bin/bash checks/core-mutants.sh --exclude-prefix cart.,sram. --preflight` (91 mutants, `excluded=24`) and the full `/bin/bash checks/core-mutants.sh --exclude-prefix cart.,sram.` (about 60 to 75 s,
expect `91 mutant(s) each detected by exactly its declared cases excluded=24`); the two Phase 12 sweeps standalone `/bin/bash checks/core-mutants.sh --table checks/mutants-hirom.tsv --expect 8 --id hirom-bank-shift`
and `--table checks/mutants-sram.tsv --expect 8 --id sram-bank-bound` (about 7 s each; add `--control` for the survival control); and the fuzz rows standalone: `/bin/bash checks/fuzz-parsers.sh`, `--control`,
`--target snapshot`, `--control --target snapshot` (20 to 35 s each; controls exit 1 with `FAIL-REASON: fuzz.planted-oob`).
Do NOT run `scripts/check.sh` in any lane, any scheduled lane, `scripts/lane-budget.sh`, a WASM tool, a hosted workflow or anything in a sibling repository.

## Attack list (the weak points, CRT-01 and CRT-02)

1. **HiROM translation, blind.** Derive the HiROM address translation BEFORE reading `tools/gen-cart.c`, `tests/core/cart_cases.h` or `c/core/bus.inc`. Write a table of at least 15 rows (including bank bits 6 and 7, a 4 MiB
   image, a 128 KiB mirror, the system-area rows `$00-$3F:0000-7FFF`, `$7E`/`$7F` work RAM, `$40-$7D`, `$C0-$FF`, `$80-$BF:8000-FFFF`) with the expected ROM index or "not ROM" for each, and only then compare it
   with the core, by a scratch test against the real `xkq_core_snes_peek` helpers (or the facade) or by reading, and report EVERY disagreement, including rows the manual is silent on.
2. **SRAM file and refusal order, blind.** Derive the layout and the order of refusals from the format text of `docs/checks.md` alone. Write your own wrong-size, truncated, header-edit, profile-edit, reserved-byte and
   trailer-only files with YOUR OWN CRC-32C (not the repository's helper), run them through the real facade (`xkq-contract`, or a scratch consumer linked against the installed facade) and report any refusal id or any
   state change that disagrees with your derivation or with the text. Check that a refusal leaves the whole machine unchanged.
3. **Mutants.** Plant at least FOUR mutants per area (HiROM and SRAM; eight or more in total) of your own, in a scratch copy of the two new tables or directly in a scratch copy of the `c/core` files, run them through
   `checks/core-mutants.sh` (or your own build), and report every survivor and every wrong-set kill, in addition to the 16 existing rows. Prefer mutants the author did not think of (an off-by-one in a mask, a
   dropped refusal id, the order of two refusals, a size-code shift, the import gate condition, the content CRC compare, the `$F0` alias bound).
4. **Unchanged confirmed surface (G4 and LoROM).** Check that `profiles/s0-ntsc-lorom.profile`, `checks/s0-profile.sh`, the six s0 ledger rows (`s0-diag-source` and the five s0 images), `tools/gen-s0.c`,
   `scripts/gen-s0.sh` and `fixtures/s0/diag-s0.spec` have not been touched for Phase 12 (the clone has one commit, so compare with the descriptions in `docs/checks.md` and with the Phase 11 sections; say plainly what you cannot
   compare), and that the LoROM acceptance set is unchanged: run YOUR OWN set of LoROM images (valid, each refusal reason, copier prefix, non-power-of-two, ambiguous header, `$FFD5` variants, type bytes) against the LoROM
   validator and compare with `docs/checks.md` and the Phase 11 behaviour, not only with the pin case `cart.lorom-validate-pin`.
5. **Vacuous-evidence hunt.** Can any `cart.*` or `sram.*` case, or either guest, pass without exercising the code? An oracle that cannot fail; a fail twin that fails for the wrong reason; an expected tag that equals the
   fill byte or aliases under a wrong map; the weak 16-bit sum of the SRAM guest (the guest also compares every cell, is that true?); expected values computed by the generator instead of written by hand; a control that
   passes with the feature removed.
6. **Import gate and snapshot refusal.** Can an SRAM import be accepted after the first advance, with a different cartridge, profile or size, or with a valid-CRC edited header, and can a snapshot of an SRAM or HiROM
   machine be taken or restored in a way that changes state or is accepted? Is SRAM content visible to the digests, the trace tool or the snapshot (the claims say it is not)?
7. **The claims.** Does each statement say more than the cited required rows prove? Is each `not_tested` line true, and is anything true and important missing from them? Is any scheduled row cited? Does any wording
   imply hardware observation, accuracy or compatibility? Are the three-source rows of `docs/cart-map-sources.md` stated honestly (rows with one or two sources: bank mask, `$40-$7D` mirror, size codes below `09H`, SRAM placement)?
8. **Lane and ruling.** Does any file change the required table `checks/mutants.tsv` (91 plus `none`; `EXPECT_MUTANTS` 91) or raise a ceiling (`checks/lane-budget.tsv`: 150 s idle, 240 s loaded) or a timeout? Read the final lane
   accounting of `docs/checks.md` critically (three idle windows, median against a baseline, attributed additions): is the median reading fair given the stated spread of a single candidate?
9. **The fuzz control fix.** `checks/fuzz-parsers.sh` gained `plant_after` for the header plant. Is the anchor right (does the plant still edit the validator the fuzz driver reaches), and does the control still fail for the
   right reason? Plant your own defect in the LoROM header guard and in the HiROM header guard and say which the default fuzz target can see (the driver creates `s0-ntsc-lorom` only; the declared-unreached ids are in the allowlist).
10. **Housekeeping.** ROADMAP, REQUIREMENTS and PROJECT for Phase 12 (STATE.md is withheld): CRT-01 and CRT-02 are Pending by design, REG-01 is v2; compare the rows with the evidence on disk.

## Mandate

- Write the HiROM table and the SRAM files BEFORE reading the repository's own tables and tests (attack items 1 and 2) and persist both in your output file; compare afterwards.
- Plant at least eight own mutants (four per area) as above; list each with the command, the cases that killed it or the statement that it survived and why. A survivor is a finding or an argued equivalence you
  re-derived, not accepted from the table.
- Write own wrong-expectation probes: flip an expected value in a core case or a contract case and confirm the check fails for the right reason (a literal in `tests/core/cart_cases.h`, a `sg_*` key of the spec, an `ASSERT` in the contract
  case), working on temp copies inside the clone (never edit a tracked file in place without restoring it).
- At least one probe each on: the claims (`claim-lint` and `claims-report` on a widened or reworded claim; a claim citing a scheduled row) and the new fuzz control.
- Persist probe lists, commands and log excerpts IN the output file, not only in the scratch directory.

## Forbidden

Committing; editing source or anything in the main tree except the one output file; running any lane (`scripts/check.sh`, any `--lane`, `scripts/lane-budget.sh`) in the main tree or the clone (lane evidence is read from
`docs/checks.md` and logs, not reproduced); hosted runs; WASM or WASI runs of any kind (no `wasmtime`, no wasi-sdk, no `wasm-replay.sh`); throughput windows; fetching third-party material; touching sibling repositories
(for example `/Users/jon/projects/libfuturo`); installing any toolchain or package. Long commands run in the background.

## Output

Exactly one file: `.planning/phases/12-cartridge-and-region-breadth/12-INDEPENDENT-VERIFICATION.md` in the main tree, written in two parts as in Phase 11:

- **Part A**: findings from the clone alone, written to disk BEFORE the withheld directory is opened (the blind HiROM table, the blind SRAM files, the mutants, the probes, the claim review).
- **Part B**: after Part A is written, open the withheld bundle and compare with the plans and reports: findings it confirms, contradicts, or adds; never edit Part A afterwards.

Shape (as in `07-INDEPENDENT-VERIFICATION.md`): Method, Verdict, Checks run, Success criteria, Requirements, Specific questions, a findings table of id, severity (B blocker, W warning, I info), evidence (file:line), proposed
disposition, plus a **STOP item list** for anything that needs a change in `c/`, `consumer/` or `include/` (those need the orchestrator, not a drive-by edit), and Recommended actions. State plainly that independence is context
freshness only, that the clone is a single commit (history checks are not independent), and which items are "read, not reproduced" (at least the lane timings, anything in git-ignored `build/`, and the absence of any hardware observation).
