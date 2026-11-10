---
phase: 02-65c816-cpu-and-bus-contract
plan: 06
subsystem: vectors-and-rights
tags: [ssts65816, g3, third-party-vectors, ledger-binding, cpu-vectors-sample, cpu-vectors-full, identity, d-22, d-23, d-24, d-28, fix-03, cpu-01, cpu-02]

requires:
  - phase: 02-65c816-cpu-and-bus-contract
    provides: plan 02-04 CPU step skeleton, vector runner and ratchet files; plan 02-14 identity record_lint; plan 02-15 mutant runner; the owner's G3 and D-23 replies recorded in 02-CONTEXT.md and 02-DISCUSSION-LOG.md
provides:
  - "docs/decisions/G3-ssts65816.md: a record of the owner's reply `approve` (2026-11-10) with agent-computed fixture bindings; scripts/g3-precondition.sh hard-stops G3-dependent work on it and on the D-23 reply"
  - "docs/decisions/phase2-deviations.md: DEV2-01 ack=yes (delegated), the D-23 reply quoted verbatim"
  - "3,060-test verbatim SingleStepTests 65816 sample, 512-row manifest and the byte-identical MIT licence text, pinned to commit 307c63f5; scripts/ssts65816-select.sh (by position, not by outcome) and scripts/ssts65816-fetch.sh (archive listing refusals, anchor and per-file verification)"
  - "check-ledger per-row third-party binding replaces the global constant; rights-detectors cases tp-approved, tp-decision-missing, tp-decision-declined, tp-decision-sha-mismatch"
  - "required row cpu-vectors-sample (L1) with ratchet pins; scheduled rows ssts65816-upstream-pin and cpu-vectors-full (L1) with real controls; runner --waivers and --no-pins; summary field waived=N"
  - "identity keys cpu_vectors.pin, sample_sha256, tests, trace_sha256, full=ran:N|not-run; identity.vectors-full verdict"
affects: [02-12, 02-13, 02-07, 02-05, 02-08, 02-09, 02-10, 02-16, 02-11]

plan_head_before: 977a0f97b62c7b776bc86b886ce1687edd3a66d8
plan_head_after: fd376b9cabe115266ac7170a869a51c57df61f06

actuals:
  tokens: 21377   # chars/4 over the realized diff excluding the vendored data (the sample and manifest add another 1,748,635 chars of verbatim third-party data)
  tasks: 3
  commits: 3

tech-stack:
  added: []
  patterns:
    - "a third-party ledger row passes only with an approved decision file whose fixture= line binds the row's id, source_rev and sha256; a hash is never permission"
    - "network data is listed before extraction (single pinned top directory, no .., no absolute path, regular files and directories only), extracted into a fresh temp dir, verified per file, then moved atomically"
    - "full-set output: per-file runner lines prefixed file=<name>, exactly one aggregate line starting ran="
    - "scheduled rows exit 2 naming the fetch command when the cache is missing, never skip"

key-files:
  created:
    - docs/decisions/G3-ssts65816.md
    - docs/decisions/phase2-deviations.md
    - scripts/g3-precondition.sh
    - scripts/ssts65816-fetch.sh
    - scripts/ssts65816-select.sh
    - fixtures/third-party/ssts-65816/sample.jsonl
    - fixtures/third-party/ssts-65816/MANIFEST.tsv
    - fixtures/licenses/MIT.txt
    - checks/ssts65816-upstream-pin.sh
    - checks/ssts65816-waivers.tsv
  modified:
    - checks/check-ledger.sh
    - checks/rights-detectors.sh
    - docs/rights-guard.md
    - fixtures/LEDGER.tsv
    - checks/cpu-vectors.sh
    - checks/cpu-vectors.pins
    - checks/cpu-implemented.txt
    - tests/core/cpu_vectors.c
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - c/core/cpu_exec.inc
    - scripts/lib/identity.sh
    - checks/identity-validate.sh
    - checks/inventory.tsv
    - checks/inventory.ids
    - docs/checks.md

key-decisions:
  - "The decision file is a record, not an agent decision: its four owner lines come from the reply `approve` as recorded in 02-CONTEXT.md and 02-DISCUSSION-LOG.md; the fixture= bindings below them are agent-computed and carry no authority"
  - "The D-23 reply `follow ur recs i approve ur recs` is recorded as DEV2-01 ack=yes, delegated; with no valid bound decision file a third-party row fails as before"
  - "Emulation mode forces the S high byte to $01 at the start and end of every instruction (the real vectors start e=1 tests with a stale S high byte)"
  - "The full set runs file by file with --no-pins; the totals (5,080,400 tests, ratchet equal to the manifest count for unlisted opcodes) are checked by the wrapper, not by a pins file"

patterns-established:
  - "a G3-dependent script starts with scripts/g3-precondition.sh and exits 1 when it fails"
  - "the waiver file lists (test, field) pairs; a waiver whose test passes is ssts.waiver-stale"

requirements-completed: [FIX-03]

duration: about 75 min
completed: 2026-11-10
status: complete
---

# Phase 2 Plan 06: G3 intake and the pinned SingleStepTests 65816 vectors Summary

The owner's G3 reply is recorded and hard-stopped on; a verbatim 3,060-test sample of the pinned SingleStepTests 65816 set is vendored with its manifest and MIT licence under a per-row ledger binding and runs in the required lane as `cpu-vectors-sample`, while the scheduled rows run all 5,080,400 vectors and re-verify the pin.

## Accomplishments

- **G3 record and precondition (Task 1).** `docs/decisions/G3-ssts65816.md` carries `gate=G3`, `decision=approved`, `date=2026-11-10`, `owner_reply=approve` and the three permissions, and says in plain words that it is a record of the owner's reply, not an agent decision. `scripts/g3-precondition.sh` exits 0 only when that file is committed and unmodified with the four lines exactly once, the G3 row is in the discussion log, and the D-23 reply is present in 02-CONTEXT.md, the discussion-log row and the committed `phase2-deviations.md` (`> owner: follow ur recs i approve ur recs` plus `DEV2-01 ack=yes`). Refusal was shown on a temp copy with the `> owner:` line removed: `PRECONDITION FAILED:` and exit 1.
- **Intake (Task 2, tracer).** The pinned set was fetched once with `--write-manifest` (512 files, 5,080,400 tests, licence sha256 and aggregate anchor `e413c8f5...` matched), the selector reproduced the sample (3,060 lines, 1,697,124 bytes, sha256 `395f4fd1...cc18`) and a second fetch without `--write-manifest` verified every file against the committed manifest. `--check-archive` exits 0 on a clean tarball and 1 on a planted symlink, hardlink, `../` entry and an entry outside the top directory (each printing `FETCH REFUSED:`). The two ledger rows, the two `fixture=` bindings and the licence copy are committed.
- **Per-row binding (D-23).** `THIRD_PARTY_ENABLED` is gone from `checks/check-ledger.sh`. A third-party row passes only if the D-27 conditions hold and its approval file has `gate=`, `decision=approved`, a dated line, a non-empty `owner_reply=` and a `fixture=<id> source_rev=<rev> sha256=<sha>` line; every failure is `ledger.third-party-unapproved` with `d27-failed=` and a `binding=` field. `rights-detectors` now has 34 cases (was 31): `tp-approved` passes and `tp-hash-only`, `tp-pending`, `tp-no-license-copy`, `tp-decision-missing`, `tp-decision-declined`, `tp-decision-sha-mismatch` each fail with that token. `docs/rights-guard.md` states the binding and the unchanged limit that a text file can be forged (review is the control).
- **Required row `cpu-vectors-sample` (L1).** `ran=3060 pass=24 fail=0 ratchet=3036 waived=0 wildcards=3598 placeholders=24 skipped=0`; its control corrupts the final `a` of the first test with a listed opcode and fails with `cpu.vector-mismatch`.
- **Scheduled rows (Task 3).** `ssts65816-upstream-pin` verifies every manifest row, the licence hash and that the selector re-derives the committed sample (8.5 s on the fetched cache; control flips one hex digit and reports `ssts.pin-drift`). `cpu-vectors-full` ran all 512 files: `ran=5080400 pass=40000 fail=0 ratchet=5040400 waived=0 skipped=0` in 58.6 s (exactly one `^ran=` line; control corrupts `v1/42.e.json` and fails with `cpu.vector-mismatch`). A missing cache is exit 2 naming `scripts/ssts65816-fetch.sh` for both rows. The runner gained `--waivers` (WAIVED lines, `ssts.waiver-stale`, malformed file `ssts.waiver-format`) and `--no-pins`; `checks/ssts65816-waivers.tsv` has a header and no rows.
- **Identity.** The record of the lane run contains `cpu_vectors.pin=307c63f5...`, `cpu_vectors.sample_sha256=395f4fd1...`, `cpu_vectors.tests=3060`, `cpu_vectors.trace_sha256=...` and `cpu_vectors.full=not-run`; `identity-validate` accepts `ran:<digits>`, `not-run`, `missing` and its control plants `cpu_vectors.full=ran:many`, reported as `identity.vectors-full`.

## Verification

- `scripts/lane-budget.sh --plan 02-06`: `CHECK RESULT: PASS (33/33 required, 33 controls, lane=required) run=20261110T075531Z-13921`, real 99.13 s at load 7.78 (idle mode, ceiling 135 s), `verdict=ok`. Slowest: checker-selftest 23 s, identity-determinism 14 s, core-purity-mutations 9 s, check-rights 8 s, check-ledger 5 s.
- Standalone: `check-ledger` clean (10 rows), `check-rights --history` clean, `rights-detectors` 34 cases none missed (and its control reports missed as required), `identity-validate --control` first token `identity.build-id` with `VALIDATE vectors-full ok` and no `identity.plant-undetected`, `identity-determinism --control` still reports its difference by construction, `core-purity`, `wasm-core-object`, `claim-lint`, `bash32-compat`, `inventory-lint` pass; `core-tests` 38 cases match `checks/core-tests.expected`; `git ls-files -- build` prints nothing.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] The CPU step did not force the S high byte to $01 in emulation mode**
- **Found during:** Task 2 (first run of the real sample)
- **Issue:** 8 of the 24 implemented-opcode tests (`42 e 1..4`, `ea e 1..4`) failed on `final.s`: the pinned vectors start `e=1` tests with an S whose high byte is not 1 (for example 0xE6B2) and expect `0x01B2` afterwards. The datasheet and the area-B research (F6, item 7) say SH is forced to 1 while E=1; the skeleton from plan 02-04 did not do it, and the hand-derived mini vectors never started with a stale S.
- **Fix:** `cpu_force_sh` in `c/core/cpu_exec.inc`, applied at the start and at the end of `xkq_core_cpu_step`; new core-tests case `cpu.emulation-sh-forced` (e=1 stale S becomes `$01B2`, e=0 S untouched), name added to `checks/core-tests.expected` in the same commit. `core-purity`, `wasm-core-object` and all mutants stay green.
- **Files modified:** c/core/cpu_exec.inc, tests/core/core_tests.c, checks/core-tests.expected
- **Commit:** 6edb9d4

**2. [Rule 3 - Blocking issue] The rights-detectors update moved from Task 3 to Task 2**
- **Found during:** Task 2
- **Issue:** Replacing the global constant in `check-ledger.sh` (Task 2) made the old `tp-*` cases miss, so the required lane would have been red at that commit.
- **Fix:** the `tp_setup` rewrite, the new cases and the `docs/rights-guard.md` text were committed together with the ledger change. Task 3 kept its other files.
- **Files modified:** checks/rights-detectors.sh, docs/rights-guard.md
- **Commit:** 6edb9d4

**3. [Rule 3 - Blocking issue] The manifest directory did not exist at the first `--write-manifest`**
- **Found during:** Task 2
- **Issue:** `scripts/ssts65816-fetch.sh --write-manifest` wrote into a directory that did not exist yet, after a complete download.
- **Fix:** `mkdir -p` of the manifest's directory before writing; the fetch was re-run (the first download left nothing behind).
- **Files modified:** scripts/ssts65816-fetch.sh
- **Commit:** 6edb9d4

**Total deviations:** 3 auto-fixed (1 bug, 2 blocking). **Impact:** the SH fix is a real CPU semantic that the plan did not list in `files_modified`; it is what makes the real vectors pass. No scope, gate or interface change.

## Notes for the next plans

- Opcode-implementing plans: the real vectors are the oracle. When an opcode is added, add its `op=XX` line and lower `pinned.sample.unimplemented` (now 3036; each `.e` file holds 4 sample tests, each `.n` file 8, files 44 and 54 hold 3 each) in the same commit. A listed opcode must then pass its sample tests and, in the scheduled lane, all 10,000 tests per file; run `checks/cpu-vectors.sh --set full` (about 1 minute, needs the fetched cache) while implementing an opcode group, since the sample is only 4 or 8 tests per file.
- The summary line of the runner now reads `ran=N pass=P fail=F ratchet=R waived=V wildcards=W placeholders=Z skipped=0`; `cpu-vectors.sh` still requires it to end in `skipped=0` and `ran` to equal the file's non-empty line count.
- `cpu-vectors-full` takes the cache from `${XKQ_SSTS65816_DIR:-build/third-party/ssts-65816}`; it is already fetched and verified on this machine (about 3.5 GB under the git-ignored `build/`). `scripts/ssts65816-fetch.sh` re-verifies against the committed manifest when run without `--write-manifest`.
- Plan 02-11: the scheduled evidence run should record `cpu_vectors.full=ran:5080400` from its own `cpu-vectors-full.log`; the required record says `not-run`. The L0 claim text still says "not tested: any commercial or third-party content"; its wording is 02-11's job (D-30), the vectors are third-party data that is tested.
- A waiver row needs a primary-source proof; none exists. `checks/ssts65816-waivers.tsv` stays header-only.
- `docs/checks.md` has the three new rows, the identity keys, the fetch command and the 02-06 duration row.

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model: the only new network endpoint is the pinned codeload URL used by `scripts/ssts65816-fetch.sh` (T-02-16 .. T-02-19 mitigations in place: archive listing refusals with `--check-archive` controls, bound approval with six detector cases, pin drift row with a control, MIT text vendored byte-identical).

## Self-Check: PASSED

- Created files exist: docs/decisions/G3-ssts65816.md, docs/decisions/phase2-deviations.md, scripts/g3-precondition.sh, scripts/ssts65816-fetch.sh, scripts/ssts65816-select.sh, fixtures/third-party/ssts-65816/sample.jsonl, fixtures/third-party/ssts-65816/MANIFEST.tsv, fixtures/licenses/MIT.txt, checks/ssts65816-upstream-pin.sh, checks/ssts65816-waivers.tsv.
- Commits 731b809, 6edb9d4, fd376b9 are ancestors of HEAD; measured commit count since the plan head is 3.
