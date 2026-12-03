---
phase: 12-cartridge-and-region-breadth
plan: "02"
subsystem: machine-core-cartridge
tags: [hirom, cart-block, validator, profile, snapshot-gate, lane-window]
requires:
  - phase: 12-01
    provides: mutant harness flags (--exclude-prefix), fuzz preflight, three-source cartridge record, B12m = 132.26 s
provides:
  - tests/core/cart_cases.h: eight cart.* core cases (LoROM pin, tracer, peek tables, validate twins, power-on fields, snapshot gate)
  - xkq_core_cart block after the ROM view of xkq_core_snes; xkq_core_snes_validate_cart and xkq_core_snes_power_on_cart (the old entries are (0, 0) wrappers)
  - one HiROM translation expression in c/core/bus.inc selected by the mapping tag
  - s0-ntsc-hirom in xkq_create/xkq_load (core and facade only), XKQ_SUPPORTED_PROFILES and both refusal-twin literals agreeing
  - xkq_core_snes_snapshot_refusal (HiROM machines have no snapshot, refused before the size query)
  - contract case create-cart-profiles plus its old-list control; fuzz allowlist rows for snes.mapping-profile-mismatch
  - docs/checks.md "Phase 12 HiROM core" and lane window 12-02
affects: [12-03, 12-04, 12-05, 12-06, 12-07, 12-08]
tech-stack:
  added: []
  patterns:
    - "refactor a confirmed acceptance set only behind a frozen pin committed first and passing on the untouched function"
    - "peek-table rows with literal file offsets, unique stamped tags and an alias audit against the shift, mask and LoROM alternatives"
key-files:
  created:
    - tests/core/cart_cases.h
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/bus.inc
    - c/core/snap.inc
    - c/facade/facade.c
    - include/xkq/xkq.h
    - checks/refusal-twin.sh
    - consumer/tests/contract.c
    - checks/s0-replay.sh
    - checks/inventory.tsv
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - tests/fuzz/xkq_fuzz.c
    - docs/checks.md
    - checks/lane-budget.tsv
decisions:
  - "HiROM $40-$7D mirror stays recorded two-source; the guest and claim text must label it a community-sourced convention (orchestrator ruling); the peek table keeps primary-sourced rows ($C0-$FF view, $00-$3F/$80-$BF upper half, WRAM) and the mirror rows ($40:0100, $7D:FFFF) as separate table entries"
  - "sizeof(xkq_core_snes) is pinned as 562544 with 8-byte pointers and 562536 on wasm32 (the ROM view holds a pointer); the cart block is 32784 bytes on every target"
  - "(mapping 1, sram_allowed 1) is a permanent snes.sram-unsupported and (0, 1) is the same until plan 12-04"
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: a9163eae28519991dfe1ce7035a374062cb790ee
plan_head_after: f852ba074a8e3b051d5e8aef4407102014f970bf
actuals:
  tokens: 95000
  tasks: 3
  commits: 7
---

# Phase 12 Plan 02: HiROM core under an explicit profile Summary

The machine core now runs a HiROM cartridge (map bytes `$21`/`$31`, 64 KiB to 4 MiB, no cartridge RAM) under the core-and-facade-only profile `s0-ntsc-hirom` through one translation expression and a profile-bound validator, while the 49-image frozen pin proves the confirmed `s0-ntsc-lorom` acceptance set did not move.

(The summary commit follows the seven task commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| 72e2223 | test(12-02): freeze the LoROM validate pin (49 images) ... | pin alone, passing on the unmodified validator, before any sys.c, sys.h or bus.inc edit |
| 6151756 | feat(12-02): cart block, HiROM validator and bus translation, tracer row at $C1:0100 | tracer: cart block, wrappers, new HiROM predicate, bus expression, cart.hirom-tracer |
| 0173020 | test(12-02): HiROM peek tables, map twins, validate twins, power-on fields and snapshot gate | six more cart.* cases, snapshot predicate in snap.inc |
| fd329c6 | feat(12-02): s0-ntsc-hirom in xkq_create and xkq_load, HiROM snapshot refusal before the size query | facade, header text, twin pin, contract case |
| 69de20a | test(12-02): fuzz allowlist rows for snes.mapping-profile-mismatch ... | HDR_IDS and FAC_IDS rows with the declared-unreached reason |
| bb05be0 | chore(12-02): lane-budget row 12-02 at 150 240 | candidate of the window |
| f852ba0 | docs(12-02): HiROM core subsection and lane window 12-02 against B12m | docs |

## What was verified

- Pin first: `72e2223` is an ancestor of `6151756`, the first commit that changes `c/core/sys.c`; `core-tests.sh` passed on the untouched validator (226 cases) and the 49 rows pass byte-for-byte after the refactor (`validate` and `power_on` both frozen, refusal leaves the 0xA5-filled envelope unchanged).
- Oracle can fail: with the bus expression changed to `<< 15` the tracer case failed at `$C1:0100`; with the bank mask changed to `0x1F` the peek table failed at row 2 (`$FF:FFFF`, expected 31, got 55). Both edits were reverted (no diff in `c/core/bus.inc` afterwards).
- Peek table (4 MiB, 10 stamped rows plus the WRAM-mirror `$01:0100` and WRAM `$7E:8100` rows), 128 KiB table, LoROM map unchanged with a twin that flips the mapping tag over the same bytes, 6 accepted sizes/modes plus 14 one-field twins and the profile twins, power-on fields (whole 32 KiB array zero from 0xA5 garbage and from 0xFF after a dirty reload), snapshot gate (core predicate, writer, restore).
- Facade: both profiles create with the same allocation count and a zero balance; unknown id prints the three-profile list; HiROM image under LoROM is `snes.header-missing`, the 32 KiB diagnostic image under HiROM is `snes.header-truncated`, both leaving the session unloaded; `xkq_snapshot` size query is OK on LoROM and UNSUPPORTED with `*needed` untouched on HiROM; `xkq_restore` of a 16-byte buffer on HiROM is `snapshot.profile`, not `snapshot.length` (shows the order). The control `create-cart-profiles-old-supported-control` ends `s0.assertions`.
- Gates: core-purity, wasm-core-object (after the `sizeof` pin was made pointer-width aware), facade-imports, `core-mutants --preflight`, inventory-lint, check-names, claim-lint, claims-report --check, bash32-compat, lane-accounting, refusal-twin (8 cases), `check-rights --history` (clean), `fuzz-parsers --preflight` and `--preflight-control` all pass. Counts: `grep -c 'cart\.' checks/core-tests.expected` 8, `supported=...hirom` twin literals 2, `snes.mapping-profile-mismatch` in the fuzz driver 2; `checks/facade-imports.allow`, `checks/mutants.tsv`, `profiles/` and `checks/s0-profile.sh` have no diff since the plan start.
- Required sweep: `core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=8` (8 equals the independent grep count); `--control --exclude-prefix cart.,sram.` exits 1 with `MUTANT none survived` and `FAIL-REASON: mutants.survived`.

## Lane record (candidate bb05be0, clean tree, one run at a time)

| Run | Real s | Load1 at start | Label | Note |
|-----|-------:|---------------:|-------|------|
| run 1 | 163.19 | 6.14 | loaded in practice (load rose to 13.4), not used | PASS 52/52; core-tests 30, core-mutants 94, s0-replay 12, check-ledger 8 |
| run 2 | 129.90 | 5.74 | idle | PASS 52/52, 52 controls; core-tests 25, core-mutants 73, s0-replay 10, check-ledger 7 |

Standalone cost first: the eight `cart.*` cases take 0.06 to 0.08 s each as separate processes (about 0.5 s together, process start included); the contract case and its control about 0.1 s. Attributed addition about 0.6 s against the plan cap of 1.0 s; running total of required additions about 0.6 s of the +6.0 s phase target (B12m + 6.0 = 138.26 s). The real-seconds difference of run 2 against B12m (-2.36 s) is inside the 36 s spread of one candidate and is not a claimed improvement. No ceiling, timeout or row was edited. Only one idle run was taken in this plan; the phase-close median of three idle runs belongs to plan 12-07.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] wasm32 static assert on the envelope size**
- **Found during:** Task 1 (`checks/wasm-core-object.sh`)
- **Issue:** the plan's pinned `sizeof(xkq_core_snes) == 562544` holds only with 8-byte pointers; on wasm32 the ROM view is 8 bytes and the envelope is 562536.
- **Fix:** pin the cart block (32784 bytes, every target) and the envelope as `sizeof(void *) == 8 ? 562544 : 562536`; the offset pins stay target independent.
- **Files modified:** c/core/sys.h
- **Commit:** 6151756

**2. [Rule 1 - Bug] The structural rule `coretest.core-recompiled` matched a comment**
- **Found during:** Task 1 (first pin run)
- **Issue:** a comment in `cart_cases.h` named `c/core/sys.c`, which the rule reads as a recompiled core source.
- **Fix:** reworded the two comments; no rule edit.
- **Commit:** 72e2223

### Plan-text adjustments

- The tracer's "same peek on a machine powered with mapping 0 returns the fill byte" cannot run: the LoROM validator refuses the HiROM image, so the twin is the refusal (as the Action text says). The tag-selects-formula twin is carried by `cart.lorom-map-unchanged`, which pokes the mapping tag of a LoROM-valid 64 KiB image after power-on and reads file 0x8100 under the LoROM formula and file 0x0100 under the HiROM formula over the same bytes.
- The facade calls the snapshot predicate after the `content == NULL` (BAD_STATE) check rather than before it, because the cart block is only meaningful once a load has happened; it is still before the fault check, the size query and any parsing.
- The pin has 49 rows (the plan asked for at least 40); the count is asserted by the case.

## Notes for the next plan (12-03)

- `xkq_core_snes_validate_cart(img, n, 1, 1)` answers `snes.sram-unsupported` permanently; plan 12-04 gives only (mapping 0, `sram_allowed` 1) a battery meaning and must leave both (1, 1) and the existing (0, 0) pin rows unchanged.
- HiROM `$40-$7D` mirror rows and the bank-mask row are community-sourced (two-source and one-source in `docs/cart-map-sources.md`): guest reads and claim text that depend on them must say so in `not_tested` wording; keep the `$C0-$FF` and `$00-$3F`/`$80-$BF` reads primary-sourced and separate. The core table already carries the `$40:0100` and `$7D:FFFF` rows beside the primary ones.
- `tests/core/cart_cases.h` helpers (`cart_build`, `cart_put_pair`, `cart_stamp`, `cart_expect_peek`, `cart_alias_audit`, `cart_build_lorom64`) are reusable for plan 12-04 `sram.*` cases; `xkq_core_snes` is now 562544 bytes and `struct xkq_machine` grew by the same cart block.
- `contract.c` has `s0_build_hirom64` for in-memory 64 KiB HiROM images; the 128 KiB file-backed guest cases of 12-03 must be dispatched before the 32768-byte check at the top of `s0_contract_case`.
- The fuzz default compile-and-fuzz run was not executed (scheduled, plan 12-07); only `--preflight` and `--preflight-control` ran.
- No scheduled lane, WASM, hosted, throughput, push or sibling-repository action was taken; G6, G7, G10, G11 untouched. No toolchain pin, dependency or third-party byte.

## Threat Flags

None. The new surface (cart block, HiROM translation, snapshot refusal) is the one the plan's threat model covers (T-12-05 to T-12-08); no new endpoint, auth path or file access appeared.

## Known Stubs

None.

## Self-Check: PASSED

- tests/core/cart_cases.h and this summary exist; commits 72e2223, 6151756, 0173020, fd329c6, 69de20a, bb05be0 and f852ba0 are ancestors of HEAD.
