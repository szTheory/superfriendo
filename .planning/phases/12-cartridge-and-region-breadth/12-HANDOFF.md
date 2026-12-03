# Phase 12 handoff (2026-12-03): executed, closed for the native part

State: plans 12-01 to 12-08 executed locally, summaries on disk. CRT-01 and CRT-02 are complete for the native part (narrowed, local, model-level, L0 diagnostic-only). REG-01 (PAL) is stopped at the source gate and stays v2. Fresh-context verification: `12-INDEPENDENT-VERIFICATION.md` (PASS WITH WARNINGS, no blocker, committed unedited), every finding dispositioned in `12-VERIFIER-RESPONSE.md`. Nothing was pushed or tagged; no hosted run, throughput or WASM window, and no sibling-repository action occurred. G4, G6, G7, G10 and G11 are untouched.

## What Phase 12 proved (native, local, model-level)

- CRT-01, claim `cart-hirom-001`: the core and facade profile `s0-ntsc-hirom` (not G4-confirmed, no profile record) maps ROM for HiROM `$21`/`$31` per hand-derived public wiring, runs an original generated guest from the HiROM reset vector, refuses ExHiROM (pinned), wrong-profile, ambiguous and truncated images. The verifier's blind derivation (930,027 ROM rows, 324,373 not-ROM rows) found no disagreement; the two coverage gaps it found (work RAM `$7E`/`$7F`, low half of `$7D`) now have permanent test rows.
- CRT-02, claim `cart-sram-001`: the profile `s0-ntsc-lorom-sram` (not G4-confirmed) models 2..32 KiB LoROM battery SRAM with an `xkq-sram-v1` file written and read through `xkq_sram_export` and `xkq_sram_import`, a power-cycle test with an original generated guest, wrong-size and refusal tests; snapshots of SRAM carts are refused. The verifier's blind file and refusal ladder agreed with the core; version-0 refusal now has a row, and the claim no longer says the trace cannot see RAM.

## What it did not prove

No hardware observation of any kind (every statement is about the model); no battery behaviour (retention, brown-out, wear); no runner flags, recordings, package or WASI support for either profile; no snapshot of HiROM or SRAM machines (refused); no ExHiROM, HiROM with RAM, or coprocessors; no PAL profile, region value, registry row, claim or code. Neither profile is G4-confirmed. The default fuzz target does not reach the HiROM validator (F-A5, declared). The verifier did not reproduce the lane and recalled (did not re-fetch) the HiROM wiring.

## Lane and budget verdict

Cumulative attributed addition 3.7 s against the +6.0 s target; three idle runs on the 12-07 candidate had a median 126.76 s (B12m 132.26 s); the final tree window of plan 12-08 is one run, PASS 52/52, 52 controls, 132.97 s idle at load 5.54 (+0.71 s against B12m, 17.03 s under the unchanged 150 s idle ceiling, 240 s loaded ceiling unchanged and not exercised). Details: `docs/checks.md` sections "Phase 12 final lane, cumulative accounting and budget verdict" and "Phase 12 plan 12-08".

## Scheduled rows added (cited by no claim)

`core-mutants-hirom` and `core-mutants-sram` (8 mutants each, standalone sweeps of about 7 s; the required `core-mutants` row stays at 91 mutants with `--exclude-prefix cart.,sram.`). Their timings and declared sets are in `docs/checks.md` (Phase 12 mutant sections) and `checks/mutants-hirom.tsv`, `checks/mutants-sram.tsv`. The scheduled lane was not run in full in this phase.

## Owner items (exactly these; nothing else is open or approved by plan 12-08)

(a) Optional, not a blocker: accept two cross-checked community sources for a diagnostic-only PAL model-assumption slice. Default: PAL stays stopped (`docs/decisions/phase12-pal-source-gate-2026-12-02.md`). Nothing in the plan set depends on it.

(b) The Phase 11 WASM window ask is regenerated after Phase 12 closes: run `scripts/wasm-window-ask.sh` on a post-Phase-12 clean frozen hash and ask for a one-line yes quoting that hash. The earlier ask's hash lapsed with every later commit, and an old yes does not carry over. Nothing is asked now; the window is not approved and not run.

> Correction 2026-12-03 (milestone 3 close): item (b) is superseded. The Phase 11 WASM window was approved by the owner and consumed once on 37678e6 (PASS, 19.79 s, one recording; `docs/decisions/phase11-wasm-window-2026-12-03.md`). It is consumed; any repeat is a new ask. Nothing about it is open. The only open item here is (a), now filed under the future milestone.
