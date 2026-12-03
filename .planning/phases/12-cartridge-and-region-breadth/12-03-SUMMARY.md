---
phase: 12-cartridge-and-region-breadth
plan: "03"
subsystem: fixtures-cartridge-guest
tags: [hirom, generator, guest, ledger, alias-audit, fail-twin, lane-window]
requires:
  - phase: 12-02
    provides: HiROM core and the s0-ntsc-hirom facade profile, cart_cases.h helpers, B12m = 132.26 s
provides:
  - tools/gen-cart.c, scripts/gen-cart.sh and fixtures/s0/diag-cart.spec (standalone original emitter; gen-s0 untouched)
  - ledger rows cart-diag-source (committed) and cart-hirom-pass, cart-hirom-fail (generated-build-only, 128 KiB)
  - ensure_cart_fixtures (own directory CHECK_OUT/fixtures/cart-source/run-a, atomic rename), called by core-tests, core-mutants and s0-replay (unguarded)
  - core cases cart.hirom-guest-pass, cart.hirom-guest-fail, cart.hirom-twin-diff
  - facade contract cases hirom-guest-pass, hirom-guest-fail, hirom-under-lorom and the control hirom-guest-wrong-expectation-control
  - docs/checks.md "Phase 12 cartridge generator and HiROM guest" and lane window 12-03
affects: [12-04, 12-05, 12-06, 12-07, 12-08]
tech-stack:
  added: []
  patterns:
    - "one independent emitter per guest family, strict key=value reader, alias audit on every build, selftest controls built from temporary specs"
    - "twin images that differ at literal listed offsets, compared by a loop over every other byte"
key-files:
  created:
    - tools/gen-cart.c
    - scripts/gen-cart.sh
    - fixtures/s0/diag-cart.spec
  modified:
    - fixtures/LEDGER.tsv
    - scripts/lib/ensure-s0-fixtures.sh
    - checks/core-tests.sh
    - checks/core-mutants.sh
    - checks/s0-replay.sh
    - checks/inventory.tsv
    - checks/dag.tsv
    - checks/core-tests.expected
    - checks/lane-budget.tsv
    - consumer/tests/contract.c
    - tests/core/cart_cases.h
    - tests/core/core_tests.c
    - docs/checks.md
decisions:
  - "The generator is a separate program (B2): tools/gen-s0.c, scripts/gen-s0.sh, diag-s0.spec, checks/s0-source.sh and the five S0 ledger rows are byte-identical to 753297c."
  - "Reads 1, 5, 7 ($40 mirror) and 10, 11 (image-size mirror) are labelled community-sourced in the spec, the docs table and the not_tested text; reads 0, 2, 3, 4, 6, 8, 9 are the primary-sourced ones."
  - "The alias audit also requires that the 15-bit shift, LoROM formula and bank-ignoring alternatives are each told apart from the truth by at least one read (the 0x1F mask cannot differ at 128 KiB), so a read set that cannot discriminate is refused."
metrics:
  completed: 2026-12-03
status: complete
plan_head_before: 5a53fab0ad46a3bc0713ad608b71e77d5f926305
plan_head_after: e632d44e58b97caa2e39e893758a34097c597ac2
actuals:
  tokens: 60000
  tasks: 4
  commits: 5
---

# Phase 12 Plan 03: Original HiROM guest, generator and ledger-bound twins Summary

A standalone C17 emitter now builds two 128 KiB HiROM guest images (pass and a fail twin that differs in one expected tag) from a literal spec, with an alias audit on every build, ledger rows that regenerate byte-identically, and guest cases through both the core and the facade.

(The summary commit follows the five commits counted in `commits:`.)

## Commits

| Hash | Message | What |
|------|---------|------|
| 06392a5 | feat(12-03): original HiROM guest generator, ledger rows and core case for the pass image | tracer: spec, emitter, script, spec and pass ledger rows, `ensure_cart_fixtures`, dag.tsv write set, `cart.hirom-guest-pass` |
| da4dd12 | test(12-03): HiROM fail twin, ledger row and twin-difference case | `cart-hirom-fail` row, `cart.hirom-guest-fail`, `cart.hirom-twin-diff` |
| 707df5d | test(12-03): facade contract cases for the HiROM guest and replay-script wiring | contract.c dispatch before the 32768-byte check, s0-replay helpers and control, inventory lists |
| 980cab6 | docs(12-03): cartridge generator and HiROM guest subsection; lane-budget row 12-03 | docs and the lane candidate |
| e632d44 | docs(12-03): lane window 12-03 against B12m | window row and paragraph |

## What was verified

- Guest outcome: pass image reports version 1, verdict `0x600d`, failure bits 0 in 8196 master clocks through the core (checked peek) and through the facade; the twin reports `0xdead` with `0x0008` (8206 clocks). The pass image under `s0-ntsc-lorom` is `snes.header-missing`, followed by BAD_STATE on advance.
- Oracle can fail: with the HiROM bank shift in `c/core/bus.inc` changed to `<< 15` (reverted, no diff afterwards) the pass guest reported `0xdead` with failure bits `0x07c0` (reads 6 to 10, as hand-derived; read 11 coincides with the true offset under that shift) and the twin `0x07c8`; the tracer failed first in the sequential suite. `hirom-guest-wrong-expectation-control` (twin fed the pass expectation) ends `EXPECTED-FAIL: s0.assertions` and `S0-CONTROL hirom-guest-wrong-expectation-control ok` is printed by `checks/s0-replay.sh --control`.
- Twin: images differ at exactly `0x807E` (tag A2 to A3), `0xFFDC` and `0xFFDE` (complement and checksum low bytes), all literals in `cart.hirom-twin-diff`; both pass the HiROM validator.
- Header written independently in the test (map byte, size code 7, complement xor checksum, byte-sum rule, reset word) and compared with the emitter output.
- `scripts/gen-cart.sh --selftest`: nine `CONTROL NAME detected` lines (strict unknown, duplicate and missing key; alias audit with a tag equal to the fill, two markers sharing a tag, an undiscriminating read set; twin equal to pass; determinism; ledger unknown pair).
- Ledger: `check-ledger` clean (51 rows); `--control` reports `ledger.hash`; pass image sha256 and the spec and script hashes unchanged when the fail row was added. Counts: `generated-build-only` 10 (8 + 2), `^cart-` 3, `cart.hirom-guest` in core-tests.expected 2.
- Regression guard: gen-s0 tool, script, spec and `checks/s0-source.sh` identical to `753297c`; the five S0 rows identical by id; `checks/s0-source.sh` passes and its `--control` ends as designed.
- Gates: inventory-lint, check-names, claim-lint, claims-report --check, bash32-compat, lane-accounting, `check-rights --history` (clean), `core-mutants --exclude-prefix cart.,sram. --preflight` (`excluded=11`) all pass.

## Lane record (candidate 980cab6, clean tree, `build/check` moved aside, one run)

| Run | Real s | Load1 at start | Label | Note |
|-----|-------:|---------------:|-------|------|
| run 1 | 132.36 | 3.54 | idle | PASS 52/52, 52 controls; core-tests 25, core-mutants 76, s0-replay 11, check-ledger 7 |

Against B12m (132.26 s) the real difference is +0.10 s, inside the 36 s spread of one candidate. Critical path (timing.txt): core-tests then core-mutants then identity-validate; check-ledger and s0-replay are off it. Standalone attribution with process start included: three core cases about 0.17 s, four contract cases about 0.32 s, four extra `gen-cart.c` compiles about 0.25 s: about 0.7 s, which is above the plan cap of 0.5 s read as process time and inside it as measured in the lane (row deltas of 1 s granularity). Both readings are recorded in docs/checks.md; running total about 1.3 s attributed of the +6.0 s target (plan figure 2.0 s). Only one idle run was taken; the phase-close median belongs to 12-07. No ceiling, timeout or row was edited.

## Deviations from Plan

### Auto-fixed Issues

None needing a rule application.

### Plan-text adjustments

- The alias audit and `--selftest` landed with the generator in Task 1 (the emitter was written once with both images); Task 1's commit holds only the pass ledger row and the pass core case, and Task 2 adds the fail row, the two further cases and the ledger re-pin (the pass hash did not move).
- The audit gained a discrimination requirement (each of the shift, LoROM and bank-ignoring alternatives must be told apart by some read). With unique tags a wrong formula can never read the expected byte except through the same offset, so the plan's per-read check alone could not fail on a read set that cannot tell the formulas apart.
- A third core case, `cart.hirom-twin-diff`, carries the twin offsets assertion (the plan placed it inside the fail-twin case).
- The fixture header words at `0xFFE0` to `0xFFFF` all point at the guest's idle loop (`$00:8176`) except reset (`$8000`).

## Notes for the next plan (12-04 and 12-05)

- `run_s0_cart_case NAME CONTENT [OTHER]` and `run_s0_cart_expected_failure NAME REASON CONTENT [OTHER]` exist in `checks/s0-replay.sh`; contract cases for 32 KiB SRAM images need their own dispatch ahead of the 32768-byte check or a name list like `s0_is_cart_case` (128 KiB size check is inside `s0_cart_contract_case`; relax it per name for the SRAM images).
- `gen-cart.c` keys are a flat strict table (`register_keys`); an SRAM section means new keys in the spec and a second image family in `make_image`, and two new ledger-mode pairs in `gen-cart.sh`. The audit and selftest controls pass for HiROM only; the spec edit re-pins `cart-diag-source` and the `source_sha256` and `build_cmd_sha256` columns of the three generated rows (the script edit changes `build_cmd_sha256` of all cart rows).
- `ensure_cart_fixtures` lists images in two loops (check and verify); add the SRAM images to both and the `outputs=` count follows. The plan counted eight `gen-cart.c` compiles across the phase; four were measured here.
- The guest's pass verdict depends on community-sourced reads (1, 5, 7, 10, 11); claim text in 12-07 must repeat the `not_tested` wording of docs/checks.md.
- CRT-01 stays Pending (no `requirements.mark-complete`). No scheduled lane, WASM, hosted, throughput, push or sibling-repository action; G6, G7, G10, G11 untouched; no toolchain pin, dependency or third-party byte.

## Threat Flags

None. The new surface (generator, spec reader, ledger mode, fixture directory) is covered by the plan's threat model (T-12-09 to T-12-12).

## Known Stubs

None.

## Self-Check: PASSED

- tools/gen-cart.c, scripts/gen-cart.sh, fixtures/s0/diag-cart.spec and this summary exist; commits 06392a5, da4dd12, 707df5d, 980cab6 and e632d44 are ancestors of HEAD.
