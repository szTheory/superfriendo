# Phase 8 (hardening slice): status 2026-12-02

Authority: `docs/decisions/post-phase7-owner-batch-2026-12-02.md` (step 1) and the standing local lane approval. Local only; nothing pushed.

| Item | Status | Evidence |
|------|--------|----------|
| Scheduled full-set spc700 row with a control | DONE | `checks/spc700-vectors-full.sh`, row `spc700-vectors-full`; 256,000/256,000, 41 s alone; two controls (last expectation corrupted; DIV V-flag mutant the 2,048 sample does not kill) both caught; inventory-lint, claim-lint, bash32-compat, check-rights --history, lane-accounting pass |
| Passing scheduled-lane log retained | DONE | `build/evidence/scheduled-lane/d03540f-pass.log` (+ `.meta`), git-ignored; summary row in `docs/checks.md`: PASS 12/12, 8 controls, 410.72 s, load 8.58 at start, spc700-vectors-full 137 s in lane |
| Phase 6-7 lane-budget rows | DONE | `checks/lane-budget.tsv` rows 06-06, 07-07, 08-01 (150/240); measured required lane: 79.28 s (9f21186), 58.71 s (7495725), 77.56 s (33a82b4, load 10.9, loaded target 240) |
| Native-vs-WASM scenario replay + `wasm-replay` run | DONE (owner batch `phase8-9-owner-batch-2026-12-02.md`) | one window consumed on 3c063a6: `checks/wasm-replay.sh --scenario-selftest` PASS in 25.2 s; Frog Hop `short.xkqr` native vs WASI digests equal (progress, video, audio) with all in-window controls caught; evidence in the decision record |

Note: the DAA 0x99->0x9A mutant survives even the full set (an equivalent-looking mutant); the control uses the DIV mutant instead.
A fix found on the way: `scripts/lane-budget.sh` refuses to run while `build/check` holds output not created by `scripts/check.sh`; use `scripts/check.sh --out` for measurements.

## WASM item: why it stopped (historical; the window was later granted and consumed, see above)
`checks/wasm-replay.sh` replays the S0 recording only; the Frog Hop scenario (ROM built by the pinned cc65, `short.xkqr`/`full.xkqr`) has no WASI path, so the item needs new replay code and a WASI SDK execution window. `docs/decisions/phase4-second-target.md` records `target_execution_authority=not-granted` and its one window was consumed; the standing approval covers local required/owner-local/scheduled lanes only. (The existing scheduled row `wasm-digest`, S0 only, did run and pass in the scheduled lane above.)

Frozen candidate for a one-line owner yes: HEAD of `main` at the time of the yes (this record's commit), `.tools/wasi-sdk-27.0` + wasmtime 50.0.1 as pinned, one bounded run: scenario `short.xkqr` (2 NMIs) native vs WASI installed runner, digest compare, local only, no hosted run, no retry. Suggested wording: "yes, one local native-vs-WASI Frog Hop short-replay window on <hash>".
