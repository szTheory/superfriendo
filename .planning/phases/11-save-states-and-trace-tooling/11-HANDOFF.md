# Phase 11 handoff (2026-12-02): discuss and plan done, nothing executed

State: 11-CONTEXT.md, 11-DISCUSS-{A,B,C}, 11-ADVERSARIAL.md, nine plans 11-01..11-09 (plan-checker found 6 blockers, all repaired in the PLAN files; 2 warnings). No code, no row, no registry entry exists yet.

Next steps (serial; plans share bookkeeping files):
1. Execute 11-01 .. 11-08 with one gsd-executor per plan (as done for Phase 10: prompt = read AGENTS.md, CONTEXT, ADVERSARIAL, prior SUMMARYs, standing local-lane approval text, local commits with the trailer, no push/tags/hosted/WASM, run long checks in the background, lane-budget row per plan, write NN-SUMMARY.md).
2. Warning to resolve at 11-01: per-plan lane caps sum to about 75 s idle against the +40 s phase budget; running-total note is in 11-01; fallbacks move rows to scheduled.
3. After 11-08, spawn a fresh-context gsd-verifier on the exclusion clone and brief produced by 11-08, then run 11-09 (triage).
4. The WASM window is NOT approved. 11-09 ends with a blocking-human item: run `scripts/wasm-window-ask.sh` on the final clean HEAD and ask the owner for a one-line yes quoting that hash.
5. Then gsd-verifier for the phase, close docs (ROADMAP, REQUIREMENTS, STATE, state.json via gsd-tools, PROJECT, audit), then Phase 12 (HiROM, battery SRAM, PAL only with a primary source) through the same full flow. Phase 12 is in ROADMAP/REQUIREMENTS (CRT-01, CRT-02, REG-01 sit in the v2 list and need promotion like STA-01/DBG-01); no Phase 12 discuss work exists.
