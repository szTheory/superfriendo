---
phase: 12-cartridge-and-region-breadth
plan: "04"
subsystem: machine-core-cartridge-sram
tags: [sram, battery, save-file, import-gate, snapshot-refusal, lane-window]
requires:
  - phase: 12-03
    provides: cart_cases.h helpers, generator, B12m = 132.26 s
provides:
  - profile s0-ntsc-lorom-sram (core and facade only, not G4-confirmed, no profile record)
  - bus_snes_sram_index (one window helper, consulted before the ROM helper in snes_device_word and snes_write)
  - c/core/sram.inc (xkq-sram-v1 export, staged import, gate) and xkq_sram_export / xkq_sram_import in the facade and header
  - snapshot.sram-unsupported predicate before the snapshot size query
  - ten sram.* core cases with an independent CRC-32C, facade status smoke inside create-cart-profiles
  - docs/checks.md "Phase 12 battery SRAM" and lane window 12-04
affects: [12-05, 12-06, 12-07, 12-08]
tech-stack:
  added: []
  patterns:
    - "validator refactor behind the frozen pin: allow_sram 0 is the old body, 1 is the battery rule set"
    - "staged import: validate every gate and field without assigning, then commit by loop"
key-files:
  created:
    - c/core/sram.inc
  modified:
    - c/core/bus.inc
    - c/core/sys.c
    - c/core/sys.h
    - c/core/snap.inc
    - c/facade/facade.c
    - include/xkq/xkq.h
    - checks/refusal-twin.sh
    - consumer/tests/contract.c
    - tests/core/cart_cases.h
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - tests/fuzz/xkq_fuzz.c
    - docs/power-on.tsv
    - docs/checks.md
    - checks/lane-budget.tsv
decisions:
  - "SRAM placement, mirror and blank-is-zero stay labelled model convention (weakly sourced) in docs and not_tested wording."
  - "xkq_core_snes_validate_cart(img,n,1,1) stays snes.sram-unsupported (a HiROM image with type 2 answers snes.cartridge-unsupported by its own header rule); the (0,0) pin rows are unchanged."
  - "A header sram_size that differs from the cartridge-derived size is sram.size when the file length matches the cartridge and sram.length when it does not (length is checked first)."
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: c6e728126157f63f6ee5ce414de74b6914fcf569
plan_head_after: 1ad7e8229ce6e4238c817a0d7ba806eedbbedd9a
actuals:
  tokens: 60000
  tasks: 3
  commits: 5
---

# Phase 12 Plan 04: Battery SRAM for LoROM, save file, import gate and snapshot refusal Summary

A LoROM cartridge with 2 to 32 KiB battery RAM now runs under the explicit profile `s0-ntsc-lorom-sram` with a bus window, an `xkq-sram-v1` save file (export at any boundary, staged import only at clock 0) and a snapshot refusal, while the confirmed `s0-ntsc-lorom` acceptance set stayed byte-identical.

(The summary commit follows the five commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| 1e65dc6 | feat(12-04): battery profile validator, SRAM window before the ROM helper, tracer round trip | tracer: `snes_validate_lorom(allow_sram)`, `sram_size` line, `bus_snes_sram_index`, `sram.window-tracer`, `docs/power-on.tsv` row `cart-sram=00` |
| 0bfc801 | feat(12-04): SRAM file export, staged import, core gate, snapshot predicate and nine sram.* cases | `c/core/sram.inc`, `snapshot.sram-unsupported`, nine cases |
| e8d63c8 | feat(12-04): xkq_sram_export/import, battery profile in create, fuzz rows, contract smoke, SRAM docs | facade, header contract text, twin literals, fuzz allowlists, docs subsection |
| baa1e17 | chore(12-04): lane-budget row 12-04 at 150 240 | window candidate |
| 1ad7e82 | docs(12-04): lane window 12-04 against B12m | window row and paragraph |

## What was verified

- Pin: `cart.lorom-validate-pin` passes unchanged after the validator refactor (`core-tests`: 237 cases at the tracer commit, 246 at the end, all matching `checks/core-tests.expected`, none skipped). `cart.hirom-validate-accept` keeps its (mapping 1, sram_allowed 1) rows untouched.
- Oracle can fail (temporary source edits, reverted, no diff afterwards): removing the `sram_size` mask failed `sram.window-tracer` (mirror at `$70:0800`); bank bound `0x71` failed the tracer at `$70:0000`; the length rule changed from `!=` to `<` failed `sram.import-refusals` row 24 (`sram.length` got `sram.crc`); the version check disabled failed row 1.
- Independent CRC-32C vectors (`123456789` gives `0xE3069283`, 32 zero bytes `0x8A9136AA`, 32 bytes `0xFF` `0x62A8AB43`) and equality with `xkq_core_crc32c` on a 1000-byte pattern; file totals 2100 and 32820, header offsets and payload `p(i) = (i & 0xFF) ^ 0xA5` are literals in the test.
- Refusals: 26 import rows plus a NULL-buffer row (every field with the trailer recomputed by the independent helper, crc rows without recompute, five lengths, NULL buffer, ordering rows) leave the whole 562 KB envelope equal to a twin copy.
- Gate and facade: gate 0 right after load, 2 after one bus access (clock moved), 1 for no-RAM, confirmed, HiROM and NULL; facade smoke inside `create-cart-profiles` (size query 2100, BUFFER_TOO_SMALL at 2099, own export imports, flipped byte is `sram.crc`, snapshot UNSUPPORTED with `*needed` untouched, restore `snapshot.sram-unsupported`); the battery profile creates with the same allocation count and a zero live-byte balance.
- Gates: core-purity, wasm-core-object, facade-imports, `core-mutants --preflight`, check-names, inventory-lint, claim-lint, claims-report --check, bash32-compat, lane-accounting, refusal-twin (both literals agree, 8 cases), `check-rights --history` (clean), `fuzz-parsers --preflight` and `--preflight-control`, `s0-replay` (10 s). `grep -c 'sram\.' checks/core-tests.expected` is 10; sram.inc has 0 `seed` code lines; fuzz counts 2 and 1; `git diff` of `checks/facade-imports.allow`, `profiles/` and `checks/mutants.tsv` is empty.
- Required sweep: `core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=21` (21 equals the independent `cart.` plus `sram.` line count); `--control --exclude-prefix cart.,sram.` exits 1 with `MUTANT none survived`, `FAIL-REASON: mutants.survived` and an `excluded=` count.

## Lane record (candidate baa1e17, clean tree, `build/check` moved aside, one run)

| Run | Real s | Load1 at start | Label | Note |
|-----|-------:|---------------:|-------|------|
| run 1 | 128.63 | 4.38 | idle | PASS 52/52, 52 controls; core-tests 25, core-mutants 73, s0-replay 10, check-ledger 7 |

Against B12m (132.26 s) the difference is -3.63 s, inside the 36 s spread of one candidate (not an improvement). Standalone, the ten `sram.*` cases take 0.06 to 0.08 s each (about 0.7 s together, plan cap 1.0 s) and the facade smoke about 0.05 s. Running total of attributed additions: about 2.0 s of the +6.0 s target (B12m + 6.0 = 138.26 s; plan figure 3.0 s). One idle run only; the phase-close median belongs to 12-07. Ceilings 150 s idle and 240 s loaded unchanged; no row or timeout edited.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] 12-02 case line superseded by the battery profile**
- **Found during:** Task 1 (first `core-tests` run crashed in `cart.hirom-validate-accept`)
- **Issue:** one line of that case asserted the interim 12-02 answer `snes.sram-unsupported` for (mapping 0, sram_allowed 1) on a no-RAM image; the plan replaces that answer for mapping 0 and a no-RAM image is accepted under the battery profile (the plan's own "no-SRAM image accepted with size 0").
- **Fix:** that one assertion now expects acceptance; every (mapping 1, sram_allowed 1) row and the (0,0) pin are untouched.
- **Files modified:** tests/core/cart_cases.h
- **Commit:** 1e65dc6

**2. [Rule 1 - Bug] Plan text for the HiROM battery-type row**
- **Issue:** the plan suggested a HiROM image with type 2 and RAM byte 1 under (1,1) answers `snes.sram-unsupported`; the HiROM validator checks the type byte first, so that image answers `snes.cartridge-unsupported`.
- **Fix:** `sram.validate-pairs` asserts `snes.sram-unsupported` for a type-0 image with a non-zero RAM byte and `snes.cartridge-unsupported` for type 2 (neither is routed into the battery rules, which would accept type 2 with byte 1). (1,1) for an accepted HiROM image is still `snes.sram-unsupported`.
- **Commit:** 0bfc801

### Plan-text adjustments

- The plan's two statements about a header size of 4096 (`sram.size` "with a consistent length" and `sram.length` for a 4096 header over a 2048 body) were reconciled by the check order: length is checked against the cartridge-derived size first, so a header claiming 4096 over a 2100-byte file is `sram.size`, and a 4148-byte file on a 2 KiB cartridge is `sram.length`. Rows and docs state this.
- The plan's reference `s0-replay` case `sram-snapshot-refused` named in the fuzz reason string does not exist yet; the string is the plan's literal text and the case belongs to plan 12-05.
- `contract.c` carries a small facade status smoke (not the full power-cycle cases of 12-05).

## Notes for the next plan (12-05)

- Facade statuses: export before load BAD_STATE, no RAM UNSUPPORTED, size query OK, short buffer BUFFER_TOO_SMALL; import gate 2 (clock != 0) BAD_STATE with the refusal id untouched. The helper `build_sram_image(img, type, sram_byte, fill)` and `sram_machine` are in `tests/core/cart_cases.h`; a guest image needs the generator (new spec keys, second family, new ledger pairs) as listed in the 12-03 summary.
- `contract.c` dispatches SRAM names inside `create-cart-profiles` only; guest cases with 32 KiB SRAM images need their own dispatch before the 32768-byte check.
- The window convention, blank-is-zero and the absence of write protection are conventions; claim text must keep the `not_tested` wording of `docs/checks.md` "Phase 12 battery SRAM".
- CRT-02 stays Pending (no `requirements.mark-complete`). No scheduled lane, WASM, hosted, throughput, push, tag or sibling-repository action; G4 profile, G6, G7, G10, G11 untouched; no toolchain pin, dependency or third-party byte.

## Threat Flags

None. The new surface (save-file import, SRAM window, snapshot refusal) is covered by T-12-13 to T-12-17 of the plan.

## Known Stubs

None.

## Self-Check: PASSED

- c/core/sram.inc and this summary exist; commits 1e65dc6, 0bfc801, e8d63c8, baa1e17 and 1ad7e82 are ancestors of HEAD.
