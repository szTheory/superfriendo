---
phase: 12-cartridge-and-region-breadth
plan: "05"
subsystem: fixtures-cartridge-sram-guest
tags: [sram, battery, power-cycle, generator, ledger, facade-status, lane-window]
requires:
  - phase: 12-04
    provides: battery profile s0-ntsc-lorom-sram, xkq-sram-v1 export/import, snapshot refusal, B12m = 132.26 s
provides:
  - SRAM guest in tools/gen-cart.c (spec section [sram-guest], keys sg_*), images diag-sram-pass.sfc and diag-sram-fail.sfc
  - ledger rows cart-sram-pass and cart-sram-fail (generated-build-only, 32768 bytes), spec and cart rows re-pinned
  - core cases sram.guest-power-cycle, sram.guest-fail, sram.guest-controls
  - eight sram-* facade contract cases and two expected-failure controls inside the existing required row s0-replay
  - docs/checks.md "Phase 12 SRAM guest and power cycle" and lane window 12-05
affects: [12-06, 12-07, 12-08]
tech-stack:
  added: []
  patterns:
    - "one emitter, two guest families: forward-branch patching with range check, independent audit per family"
    - "oracle controls at the guest level (no import, valid-CRC flipped byte, same-machine reload, impossible expectation)"
key-files:
  created: []
  modified:
    - tools/gen-cart.c
    - scripts/gen-cart.sh
    - fixtures/s0/diag-cart.spec
    - fixtures/LEDGER.tsv
    - scripts/lib/ensure-s0-fixtures.sh
    - tests/core/cart_cases.h
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - consumer/tests/contract.c
    - checks/s0-replay.sh
    - checks/inventory.tsv
    - checks/lane-budget.tsv
    - docs/checks.md
decisions:
  - "The SRAM guest keeps every number as a spec literal (sg_* keys); the generator audit checks the hand-derived sum 0xFC00 independently (cart.expect) and refuses a pattern whose first byte aliases blank or fill (cart.alias)."
  - "Header size 4096 over a 2048-byte body with a consistent file length is sram.size (length is checked against the cartridge first); a 4148-byte file on a 2 KiB cartridge is sram.length. This reconciles the plan's two statements the way plan 12-04 already did."
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: 45c7f535dbdea9f6dfe7a96a062dba5cf7d68221
plan_head_after: 5006a89238a4fb99882989c261008f6264da5ab6
actuals:
  tokens: 50000
  tasks: 3
  commits: 6
---

# Phase 12 Plan 05: SRAM guest, real power cycle and facade status table Summary

An original 32 KiB LoROM guest writes its own save data into the 2 KiB battery RAM, loses it across a modelled power cycle without the exported file and finds it again with the file, through both the core and the installed facade, with controls that fail for the declared reasons.

(The summary commit follows the six commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| c6449ce | feat(12-05): SRAM guest in the cartridge generator, spec re-pin, ledger row and power-cycle tracer | tracer: spec keys, emitter, audit, `cart-sram-pass`, `sram.guest-power-cycle` |
| 78318b6 | test(12-05): SRAM fail twin, third and fourth ledger rows and the core controls | `cart-sram-fail`, selftest controls, `sram.guest-fail`, `sram.guest-controls` |
| 20cfc7e | test(12-05): facade contract cases ... | eight `sram-*` cases, two controls, s0-replay wiring, inventory lines |
| 53fcc81 | docs(12-05): SRAM guest and power cycle subsection | guest definition, arithmetic, controls, limits |
| dc9349e | chore(12-05): lane-budget row 12-05 at 150 240 | window candidate |
| 5006a89 | docs(12-05): lane window 12-05 against B12m | window row and paragraph |

## What was verified

- Guest outcome (core and facade): boot 1 reports version 1, verdict `0x600d`, failure bits 0, kind 1, sum `0xFC00` in 1483430 master clocks (about 4.2 frames of the 8-frame watchdog); the export is 2100 bytes, payload equals the literal pattern from an independent function and the trailer equals the independent CRC-32C; boot 2 on a NEW machine (other seed) with the file imported before the first advance reports kind 2, sum `0xFC00`, PASS in 973600 clocks.
- Controls, each ending as declared: boot 2 without import is kind 1 (power cycle without a file loses the data); payload byte 100 changed `0xC1` to `0xC0` with the trailer recomputed independently is accepted by the import and the guest reports `0xdead`, bits `0x0006`, sum `0xFBFF`, kind 2; the same machine reloaded with a new seed has an all-zero array (checked through the struct in the core and through the export in the facade) and reads blank; the twin reports `0xdead`, bits `0x0002`, kind 1; an impossible expectation (`0xFC01` against the pass image, and the facade control `sram-power-cycle-wrong-expectation-control`) is rejected, and `sram-wrong-size-files-wrong-id-control` ends `EXPECTED-FAIL: s0.assertions`.
- Twin: the two images differ at exactly `0x025F` (sum immediate low byte 0x00 to 0x01), `0x7FDC` (0xF7 to 0xF6) and `0x7FDE` (0x08 to 0x09), all literals in `sram.guest-fail`, every other byte compared by a loop.
- Ledger: the spec re-pin and the four generated rows (`cart-hirom-pass`, `cart-hirom-fail`, `cart-sram-pass`, `cart-sram-fail`) hold both ways (`check-ledger` clean, 53 rows; `--control` reports `ledger.hash`). HiROM image hashes unchanged: `86dc8fce0b87...` and `a7ce668d4bd2...` (repin script printed them before and after; the Task 1 commit message carries them). `git diff 753297c` of `tools/gen-s0.c`, `scripts/gen-s0.sh`, `fixtures/s0/diag-s0.spec`, `checks/s0-source.sh` is empty.
- `gen-cart.sh --selftest`: twelve `CONTROL NAME detected` lines, three new (SRAM xor `0x00` refused as `cart.alias`, wrong pass sum literal refused as `cart.expect`, equal twin sum refused).
- Facade status table (`sram-facade-status`): L0, before load, no-RAM cartridge under the battery profile, confirmed profile, NULL arguments, size query, 2099 capacity, exact buffer, own export import at clock 0, BAD_STATE after one advance with the refusal id untouched. `sram-snapshot-refused`: snapshot size query and full buffer UNSUPPORTED with outputs untouched, restore of a foreign 528476-byte snapshot `snapshot.sram-unsupported`, export unchanged. `sram-wrong-size-files`: lengths 0, 51, 52, 2099, 2101 and 4148 are `sram.length`, headers 4096 and 3000 with a consistent length and recomputed trailer are `sram.size`, flips in header, payload and trailer are `sram.crc`, NULL bytes is INVALID_ARGUMENT, and the export is byte-identical after every refusal.
- Existing `refusal-sram` and `refusal-unsupported-chip` (and every other s0-replay case) pass unchanged: `s0-replay` standalone and `--control` ran green.
- Gates: inventory-lint, check-names, claim-lint, claims-report --check, bash32-compat, lane-accounting, `check-rights --history` clean, `core-mutants --exclude-prefix cart.,sram. --preflight` (91 mutants, `excluded=24`), `fuzz-parsers --preflight`, and the whole required lane (facade-imports, core purity, core-mutants sweep at 91) passed 52/52 with 52 controls.

## Lane record (candidate dc9349e, clean tree, `build/check` moved aside to `build/check.pre-12-05`, one run)

| Run | Real s | Load1 at start | Label | Note |
|-----|-------:|---------------:|-------|------|
| run 1 | 130.81 | 2.83 | idle | PASS 52/52, 52 controls; core-tests 25, core-mutants 74, s0-replay 12, check-ledger 8 |

Against B12m (132.26 s) the difference is -1.45 s, inside the 36 s spread of one candidate (not an improvement, measures nothing). Row deltas against the B12m medians: core-tests -1, core-mutants -2, s0-replay +2, check-ledger +1 (1 s granularity). Standalone attribution with process start: three core cases 0.42 s, eight contract cases about 0.8 s plus two control cases about 0.2 s, two more ledger rows about 0.3 s: about 1.7 s against the plan cap of 2.0 s. Running total of attributed additions: about 3.7 s of the +6.0 s target (B12m + 6.0 = 138.26 s; plan figure 5.0 s, reserve about 2.3 s). One idle run only; the phase-close median belongs to 12-07. Ceilings 150 s idle and 240 s loaded unchanged; no timeout or required row edited.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Uninitialised allocator hook in a new contract case**
- **Found during:** Task 3 (first s0-replay run, `sram-snapshot-refused`)
- **Issue:** `new_s0_loaded` does not call `hook_init`; the case passed a stack hook that was never initialised, so the destroy accounting printed garbage.
- **Fix:** `hook_init(&h2, HOOK_COUNTING)` before use.
- **Files modified:** consumer/tests/contract.c
- **Commit:** 20cfc7e (fixed before the commit; the failing run was not committed)

### Plan-text adjustments

- The plan's two statements about a header claiming 4096 bytes were reconciled by the check order that plan 12-04 implemented: a 2100-byte file whose header says 4096 (trailer recomputed) is `sram.size`, a 4148-byte file on a 2 KiB cartridge is `sram.length`; both rows exist in `sram-wrong-size-files`.
- Ledger mode and the fixture loops were extended pair by pair as the plan listed (pass in Task 1, fail in Task 2). The generator writes all four images on every build from Task 1 on (`generate` has one output path); only the ledger and fixture lists grew per task.
- Dispatch of the SRAM contract names sits after the HiROM dispatch and before the 32768-byte check, through `s0_is_sram_case`, as planned; `s0_is_cart_case` itself was not extended.
- The two controls `*-wrong-expectation-control` and `*-wrong-id-control` share the production functions through an argument (expected sum or id), so the control cannot drift from the case.

## Notes for the next plan (12-06)

- The SRAM images live in `CHECK_OUT/fixtures/cart-source/run-a` with the HiROM images (`ensure_cart_fixtures` now lists four). `gen-cart.c` has a second family (`sg_*` keys, `sg_emit_guest`, `sg_alias_audit`); a PAL or other family needs its own keys and ledger pairs, and any spec or script edit re-pins `cart-diag-source` and the `source_sha256`/`build_cmd_sha256` of all generated cart rows (the repin helper approach: compute hashes from the files, print the image hashes before and after).
- Facade helpers in `contract.c`: `sg_*` (CRC, pattern, run with 8-frame watchdog, export check); core helpers in `cart_cases.h`: `run_cart_guest`, `sg_boot_machine`, `sg_expect`.
- Claim text in 12-07 must repeat the `not_tested` wording of docs/checks.md: SRAM bytes are outside `write_state` (digests and the trace/diff tool cannot see them), placement, mirrors, blank-is-zero and absent write protection are model convention.
- CRT-02 and CRT-01 stay Pending (no `requirements.mark-complete`). No scheduled lane, WASM, hosted, throughput, push, tag or sibling-repository action; G4 profile, G6, G7, G10, G11 untouched; no toolchain pin, dependency or third-party byte.

## Threat Flags

None. The new surface (generator section, ledger rows, contract cases) is covered by T-12-18 to T-12-21: the power-cycle oracle can fail (no-import, flipped byte, twin, impossible expectation, per-byte compare beside the sum), the same-machine reload is zero-checked, the HiROM hashes were printed unchanged, and every guest run has an 8-frame `guest.timeout`.

## Known Stubs

None.

## Self-Check: PASSED

- tools/gen-cart.c, fixtures/s0/diag-cart.spec, consumer/tests/contract.c and this summary exist; commits c6449ce, 78318b6, 20cfc7e, 53fcc81, dc9349e and 5006a89 are ancestors of HEAD.
