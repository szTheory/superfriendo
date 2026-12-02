status: confirmed
decision: phase8-9-owner-batch
owner_reply_date: 2026-12-02
owner_reply: just follow ur recs for everything keep going until done with milestone dont bother me
owner_reply_attribution: owner-direct
context: given after the owner was told a WASM toolchain window and fixture/toolchain authority decisions were the only stops

# Phase 8 and 9 owner batch (2026-12-02)

The owner's words above approve exactly these recommendations, and nothing else. The owner approved them
ahead of seeing the exact window proposal (the frozen candidate commit hash was not yet known when the
owner replied); the hash is recorded below at the time of use.

## (a) One local native-vs-WASI Frog Hop short-replay window
- Scenario: `short.xkqr` (2 NMIs) of the original "Frog Hop" scenario, ROM built by the pinned cc65 and the in-repo generators.
- Frozen candidate: HEAD of `main` at the time of the run (recorded in the window record below), pinned `.tools/wasi-sdk-27.0` and wasmtime 50.0.1.
- Exactly one digest compare, local only, no hosted run, no retry.
- Window-consumption bookkeeping follows `docs/decisions/phase4-second-target.md` (`replay_status`, `replay_evidence`, `execution_window`, retention note); the result, including a failure, is recorded honestly below.
- `target_execution_authority` stays `not-granted` for anything else.

## (b) Standing local lane approval, continued
`docs/decisions/standing-local-lane-approval-2026-12-02.md` is read as continuing for local required, owner-local and scheduled lane runs through Phase 9.
Not covered: hosted runs, throughput windows, tags, release, Actions, G6, G7, G10, G11, and the G3-class DSP fixture decision.

## Also recorded
- `docs/decisions/G-cc65-toolchain.md` ("original scenario source only") is read as covering two original scenarios (Frog Hop and Prism Pad); no other assembler, coprocessor, imported tile or map data, or committed binary above 32 KiB is covered.

## Window record
Window (a) is CONSUMED (2026-12-02, one run, no retry):
- command: `/bin/bash checks/wasm-replay.sh --scenario-selftest` (new scenario variant; the S0 `--selftest` path is unchanged)
- frozen candidate: `3c063a695f83d3c610f307d4ad124f56836736bb`, source tree sha256 `5a261b56bc57181954f8126900cb1c66d968a437d101d8414b378d92c95cf71c`
- toolchain: `.tools/wasi-sdk-27.0`, wasmtime 50.0.1 (c307ec81d 2026-10-29)
- workload: Frog Hop ROM `c1de745f...dc03` (built by the pinned cc65), `short.xkqr` sha256 `9e177e79...dd0b`, requested_end 990000 clocks, `fixtures/scenario/expected-short.expect` (17 assertions, WRAM state block)
- result: PASS. Native and WASI runs both held every assertion; progress, video, audio and descriptor streams matched byte for byte. Digests (repeatability observations only): progress `98c901e5...4358`, video `cadec159...e92f`, audio `94e1385d...1c5e`.
- in-window controls all caught: output collision, scenario ROM without or with a wrong `--workload-content-sha256` refused `package.fixture-content`, concurrent native runs, stream-hash, digest-mismatch, workload-mismatch, profile-mismatch, stream-missing, completion-missing, output-inventory, resume refusal, runtime-missing, module-missing, Wasmtime trap.
- wall time 25.2 s (load average about 6.4 at start).
- evidence: `build/evidence/phase08-wasi-scenario-replay/run.rLZ2ap/evidence/evidence.tsv` and `build/evidence/phase08-window.log` (git-ignored; retention not guaranteed after a canonical output cleanup, same as the RUN-05 record)
- consumer change: `xkq-run` gained `--workload-content-sha256 HEX` (package-bound runs only); without it a non-fixture ROM is still refused `package.fixture-content`.
- scope: determinism control only, not browser qualification, not hardware accuracy; `target_execution_authority` remains `not-granted` for any further target run.
