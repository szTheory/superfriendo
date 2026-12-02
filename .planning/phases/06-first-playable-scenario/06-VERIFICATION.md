# Phase 6 verification (goal-backward), 2026-12-02

Scope: requirements PPU-01, PPU-02, FIX-05 against ROADMAP Phase 6 success criteria 1-3. Local standalone evidence only. NO lane window
(required, owner-local, scheduled, throughput) was run; every "pass" below is a single standalone check run, not lane evidence. No
hardware, accuracy or compatibility claim is made anywhere.

## Goal
"A source-built, rights-cleared homebrew scenario replays from an input recording with semantic game-state assertions. PPU, HDMA and
interrupt behaviour is sufficient for that scenario, and the result is claimed as a scenario, not as compatibility."

## Criterion 1: replay with semantic assertions and frame digests, labelled scenario, L4, not-tested list
Status: MET locally, with one stated deviation and one pending window.

| Evidence | Where | Result |
|----------|-------|--------|
| Original-asset scenario "Frog Hop" (not Castle Platformer; owner batch 2 item 2), source-built with the pinned cc65 V2.19, ROM sha256 `c1de745f...`, generated-build-only | 06-05 (`fixtures/scenario/`, `scripts/build-scenario.sh`) | built twice byte-identical (HANDOFF-scenario.md); rebuilt by `checks/scenario-replay.sh` and compared to `rom.sha256` |
| Model-derived WRAM state block asserted through the new `guest.wram.ADDR.WIDTH` field (13 words per run; short 17 assertions, full 17) | `expected-{short,full}.expect`, derived by `tools/scenario-model.c`, never from an emulator run | all hold on the integrated core: short (2 NMIs: px 26, pad 0x0100, column 4, speed 2), full (210 NMIs: px 218, score 40, coins 6, face 1, scx 98, column 28, speed 2, yfix 0xB000) |
| 23 hand-derived pixel colours at frames 5, 20, 62, 210 (sky, grass, dirt, frog body/eye/belly, airborne frog, coin shine, collected coin gone), arithmetic in `expected-pixels.expect` | assets.spec palettes and art, not an emulator run | all 23 hold (40/40 assertions on the full run) |
| Frame digests | runner output | two full runs give equal progress, video and audio digests; labelled repeatability only |
| Negative controls | `checks/scenario-replay.sh --control` | six mutations each rejected with its own reason: wrong WRAM value, wrong pixel (one colour bit), one input event removed (state changes), malformed or out-of-range `guest.wram` field, S0 expectation with no semantic guest assertion, changed ROM byte |
| Recording limit | `REC_MAX_END` 100000000 | `end=100000000` accepted and run (`scenario-replay`); `end=100000001` refused `recording.limit` (required consumer test `recording_refuse_limit`, `bad-recordings.sh`) |
| L4 claim record, label "original-asset scenario Frog Hop", profile `s0-ntsc-lorom` (G4-confirmed model profile), not-tested list of five entries | `claims/owner-local/scenario-frog-hop-001.claim` | `claim-lint` clean; `claim-check --claims-dir claims/owner-local` accepts it structurally with a synthetic PASS record and refuses it (`claim.evidence-not-passed`) with none |

Timing assumptions: the model's frame rules (vblank m at 46969 + m*357368; frame N shows the state after NMI N-1; input events 180000
clocks after a vblank; first counted NMI is vblank 1) agreed with the core on the first run. No model or expectation was changed to
fit the core, and no emulator output was copied into an expectation. The independent hand derivation of the pixel positions also
matched on the first run, including the core's sprite rule (an OAM Y byte Y puts the first sprite row at screen row Y+1; the game
writes Y = yfix_hi - 1).

Deviation from the roadmap text: criterion 1 names a Castle Platformer rebuild. The owner batch of 2026-12-02 (batch 2, item 2)
replaced it with an original-asset scenario that is explicitly not labelled Castle Platformer; the claim and this record say so.

Pending: the L4 claim is NOT citable. It needs an owner-local lane run in which `scenario-replay` passes in the same run
(`scripts/check.sh --lane owner-local`, which needs the pinned cc65 prefix: `/bin/bash scripts/cc65-toolchain.sh --install`). The row is
owner-local because no ROM may be committed; there is no required-lane replay of this scenario by design.

## Criterion 2: BG modes 0/1, OBJ, scroll, CGRAM/VRAM, HDMA, NMI/IRQ; mid-scanline writes timestamped; original diagnostics with negative controls
Status: MET locally as modelled behaviour; stated model limits.

- 16 `ppu.*` core cases (`checks/core-tests.expected`, 155 cases, `core-tests` green): write log with line and horizontal timestamps and a
  moved-one-line negative control (`ppu.write-log`), guest IRQ raster (`ppu.irq-raster`), multiply/divide (`ppu.muldiv-guest`, `-bus`), mode 1
  BG, scroll, OBJ (size, priority, limit, OAM port), HDMA patterns 0-4, counter, channels, indirect, guest-driven.
- Mid-scanline: a write at any horizontal position is logged with its (line, horizontal) timestamp and takes effect from the next line
  boundary by a stated model rule; in-line effects are NOT modelled and are on the not-tested list of `claims/ppu-model-001.claim` (L0, model
  wording). Not a hardware claim.
- Mode 0 is the pre-existing zero-scroll BG1 path; the scenario uses mode 1 only.
- The scenario itself exercises NMI, auto-joypad, DMA to VRAM/CGRAM/OAM, mode 1 BG1 scroll, OBJ, multiply and divide; it uses no HDMA and no IRQ.

PPU-01 evidence completeness decision: the diagnostics are in-test original guests and register scripts (`tests/core/ppu_cases*.h`), i.e.
source code in the test binary, not file fixtures, so no `fixtures/LEDGER.tsv` rows or generator extensions are required by FIX-01/FIX-02
and none were added. This is accepted and documented here. Promote a diagnostic to a generated file fixture (a `tools/gen-*.c` extension
plus an `n-a-original` ledger row) only if a file-level ROM is wanted. The only new fixture file in 06-06, `expected-pixels.expect`, has
its ledger row (`scenario-expected-pixels-expect`; `check-ledger` clean, 31 rows).

## Criterion 3: observational hardware-register tests need an authored expected-result note; claim check rejects an L3 citation without one
Status: MET (FIX-05, commit 887a5b3, `claim.l3-no-expected-note`; the claim-check sweep proves three refusal mutants and one positive control; re-run in
this task via `claim-check` main mode with a synthetic results file: sweep lines unchanged).

## Requirements
| Requirement | Verdict |
|-------------|---------|
| PPU-01 | Complete locally. Model rules, in-test diagnostics with negative controls; required lane window not run. |
| PPU-02 | Complete locally as the original-asset scenario Frog Hop (not Castle Platformer, not compatibility). Owner-local and required lane windows not run; claim not citable until the owner-local lane passes. |
| FIX-05 | Complete (unchanged). |

## Checks run standalone in 06-06 (not lane evidence)
`core-tests` (155 cases) , `s0-replay` and `--control`, `consumer-ctest` (54 tests incl. `contract_s0_wram-before-load`, `contract_s0_wram-bounds`),
`scenario-replay` and `--control`, `scenario-build --offline`, `check-ledger`, `inventory-lint`, `claim-lint` (scope, `--corpus`),
`core-purity`, `facade-imports`, `wasm-core-object`, `audio-observer`, `runner-output`. `check-rights --history` is run at the commit that
adds the fixture (see the commit log).

## Lane windows needed (each needs a one-line owner yes on the frozen candidate)
1. Required lane: new `contract_s0_wram-*` tests, the changed `limit` recording test, the updated `LEDGER`, and the `s0-replay`/`consumer-ctest`
   interaction with the modified expectation engine (`scripts/check.sh --lane required`).
2. Owner-local lane: `scenario-replay` (and `scenario-build`) with the pinned cc65 prefix installed; this is what makes
   `claims/owner-local/scenario-frog-hop-001.claim` citable (`checks/claim-check.sh --claims-dir claims/owner-local` against that run's results).
3. Scheduled lane: `scenario-expected`, `cc65-pin` (no window decided yet).
4. No throughput window is needed for this phase.

## Remaining / not done
- No required-lane row replays the scenario (by design: generated-build-only ROM).
- Owner-local `scenario-replay` takes about 16 s (control 25 s) plus a consumer rebuild; the 300 s inventory timeout is generous and could be tightened
  after a measured lane run.
- wasm/native replay equality for the scenario was not attempted (`checks/wasm-replay.sh` is not extended); the digests are native-only repeatability.

## Lane evidence (added 2026-12-02; local, ignored `build/evidence/phase7-lane/`)
- Required lane, 9f21186, clean: PASS 48/48 rows and 48 controls in 79.28 s (`lane4.log`), after three earlier failing runs fixed in the
  Phase 7 commits (see 07-VERIFICATION.md). It covers the Phase 6 `core-tests` ppu.* cases (now inside the 160-case inventory), core-mutants
  with the six `sys-*` mutants, `consumer-ctest` and the `s0-replay` interaction.
- Owner-local lane, 9f21186, clean, after `scripts/cc65-toolchain.sh --install`: PASS 2/2 (`scenario-build` 8 s, `scenario-replay` 45 s), run
  20261202T041930Z-12157. `checks/claim-check.sh --claims-dir claims/owner-local --results <that results.tsv>` accepts
  `scenario-frog-hop-001` (L4) structurally.
- Claim status: `claims/owner-local/scenario-frog-hop-001.claim` is citable as an original-asset scenario (not Castle Platformer, not
  compatibility, not hardware) on the strength of that one local, clean-tree run. It is not repeated, not hosted, and every not-tested line
  stands. The ROADMAP SC1 text already records the Frog Hop substitution; the independent-verification warnings are closed: pinned cc65
  installed and replay run, the HDMA counter mutant is killed (`sys-hdma-linecount-mask`, commit 9bdc884/7bd16f4), mid-line effects stay
  not-tested by claim.
- Remaining Phase 6 notes: wasm/native replay equality for the scenario not attempted; the 300 s scenario-replay timeout is loose (45 s measured).

## Verdict (2026-12-02)
PPU-01, PPU-02, FIX-05: complete as local, model-level, lane-evidenced results. Phase 6 complete.
