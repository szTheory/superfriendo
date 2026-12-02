# HANDOFF: original "Frog Hop" scenario (06-05a/b/c)

Written 2026-12-02 by the 06-05 agent. No accuracy, compatibility or hardware claim is made or implied. The scenario is
original to this repository and is NOT Castle Platformer and implies no compatibility with it (owner batch 2, item 2).

## UPDATE 2026-12-02 (06-06): the four blockers below are resolved

1. Multiply/divide landed in 06-02. 2. `REC_MAX_END` is 100000000 (full.xkqr runs; boundary tested). 3. `guest.wram.ADDR.WIDTH` exists
(facade `xkq_read_wram`, `consumer/expect.c`); `expected-*.expect` now carry the WRAM assertions themselves (the `.wram` files remain
as the authored list). 4. The PPU renders; `fixtures/scenario/expected-pixels.expect` holds 23 hand-derived pixels. Owner-local row
`scenario-replay` (`checks/scenario-replay.sh [--control]`, rung L4) replays both recordings on the core: all assertions held on the first
run, no model change was needed. Claim: `claims/owner-local/scenario-frog-hop-001.claim` (not citable until an owner-local lane run).
Verification record: `06-VERIFICATION.md`. Lane windows pending (no owner yes given). The sections below are the original 06-05 handoff.

## What exists

| Part | Files |
|------|-------|
| cc65 pin (06-05a) | `docs/decisions/cc65-pin.tsv`, `cc65-license-basis.tsv`, `G-cc65-toolchain.md`, `scripts/cc65-toolchain.sh`, `checks/cc65-pin.sh`; local prefix `.tools/cc65-2.19` (git-ignored) |
| assets (06-05b) | `fixtures/scenario/assets.spec`, `tools/gen-scenario-art.c`, `tools/gen-scenario-tables.c`, `scripts/gen-scenario-assets.sh` (one 4672-byte blob, ledger row `scenario-assets`, generated-build-only) |
| game (06-05c) | `fixtures/scenario/frog-hop.s`, `consts.inc` (rules and WRAM map), `link.cfg`, `inputs.spec`, `rom.sha256`; `tools/sfc-header-fix.c`, `tools/scenario-model.c`; `scripts/build-scenario.sh`, `scripts/scenario-expected.sh`; `checks/scenario-build.sh` |
| expectations | `fixtures/scenario/expected-{short,full}.{expect,wram}`, derived by `tools/scenario-model.c` from the rules and the input script, never from an emulator run |

Pinned ROM: `fixtures/scenario/rom.sha256` (`c1de745f...`, 32768 bytes, LoROM, header checksum 0x5b5c, reset $8000). Built twice, byte-identical.

## Build

```
/bin/bash scripts/cc65-toolchain.sh --install      # only networked step; fetches the pinned source only
/bin/bash scripts/build-scenario.sh --out DIR      # DIR/frog-hop.sfc, short.xkqr, full.xkqr, identity.txt
/bin/bash checks/scenario-build.sh [--control]     # owner-local row: rebuild twice, pin, header, identity, five controls
```

`identity.txt` names which `ca65`/`ld65` built the ROM; a `PATH`/Homebrew assembler (V2.18, `N/A` build id) is never used and a
`CA65`/`LD65` override or a binary not matching the install-time record fails with `cc65.binary-mismatch`.

## Game contract (documented WRAM, bank $7E, see `consts.inc`)

Report subset `$7E:1F00` version u8 = 1, `$7E:1F0B` nmi_count u16 (S0 report layout offsets). State block at `$7E:1F40`: magic `$4648`, frame,
px, yfix (8.8), vy (8.8), score, pad ($4218 word), onground, coins, face, scx, column ($4214 quotient), speed ($4216 product).
Uses mode 1 BG1 (64x32 map), one 16x16 OBJ, BG1 scroll, hardware multiply and divide, general DMA to VRAM/CGRAM/OAM, NMI, auto-joypad, VRAM
writes from NMI. No IRQ, no HDMA, no APU port, no SRAM. Input: Right/Left/B/Y (wire bits 7/6/0/1).

Timing model the expected values rest on (documented in `tools/scenario-model.c` and `inputs.spec`): vblank m at 46969 + m*357368 (seed
0123456789abcdef), auto-read capture 384 clocks later, input events 180000 clocks after a vblank, first counted NMI is vblank 1. The NMI handler
waits for HVBJOY bit 0 to set and then clear before reading `$4218` (the auto-read starts after the NMI).

Expected values (model): short = 2 NMIs, px 26, pad 0x0100, score 0, column 4, speed 2, yfix 0xB000. Full = 210 NMIs, px 218, yfix 0xB000, vy 0,
score 40, coins 6, face 1, scx 98, column 28, speed 2 (the full list is `expected-full.wram`).

## What blocks running it against the integrated core (all outside this task's file scope)

1. **Multiply/divide are not in the core yet** (`$4202-$4206` write, `$4214-$4217` read return open bus). The game uses both, so px saturates at
   496 and the rest of the state is wrong until PPU/ALU work (06-02) lands. This is the parallel agent's scope.
2. **Recording limit**: `consumer/recording.h` `REC_MAX_END` is 1,000,000 master clocks (about 2.8 frames). `short.xkqr` fits (end 990000); `full.xkqr`
   (end 75274249) needs `REC_MAX_END` raised, with the 4096-event and file limits unchanged.
3. **Expectation engine**: `consumer/expect.h` exposes only the 16-byte report at `$7E:1F00` (`xkq_read_report`, `c/facade/facade.c`), and for the S0
   profile `xkq-run` refuses an expectation without a `guest-verdict` assertion (`expect.guest-verdict`). The scenario has no verdict word. It needs a
   `guest.wram.ADDR.WIDTH` field (or a scenario profile) so `expected-*.wram` can be asserted (grammar in those files: `wram ID $7E:ADDR WIDTH == VALUE`).
   `expected-*.expect` uses only existing fields; to run it today append any `assert guest-verdict guest.report.verdict == N` line.
4. **Visual output** needs the PPU work (mode 1 composition, OBJ, scroll); until then video digests are meaningless and no pixel assertion is authored.

## How to run once 1-3 are done

```
build/.../xkq-run --content DIR/frog-hop.sfc --recording DIR/short.xkqr --profile s0-ntsc-lorom --expect fixtures/scenario/expected-short.expect
build/.../xkq-run --content DIR/frog-hop.sfc --recording DIR/full.xkqr  --profile s0-ntsc-lorom --expect fixtures/scenario/expected-full.expect
```
then compare the WRAM values with `expected-*.wram` (state block `$7E:1F40`). A disagreement means the model or the game is wrong: re-derive by hand
(`tools/scenario-model.c ... trace` prints one line per frame), say which side was wrong, never paste the run's value into the expectation.

## Evidence gathered now (scratch, not committed, not a claim)

- Stock core, current tree: `xkq-run` accepts the ROM (header valid under `xkq_core_snes_validate`) and short.xkqr runs; `report-version`, `nmi-count == 2`
  and `input-events == 1` assertions pass (with a dummy verdict assertion added only to satisfy the refusal above). The CPU, NMI, WAI, auto-joypad and
  DMA paths therefore execute on the integrated core; frame counts agree with the model.
- Scratch copy of the tree in the session scratchpad with three local-only edits: the report window moved to `$7E:1F41`/`1F51`, `REC_MAX_END` raised,
  and a throwaway multiplier/divider shim in `sys.c`. With those, every state word of both recordings equalled the model's derivation (short: frame 2, px 26,
  pad 0x0100; full: frame 210, px 218, score 40, coins 6, face 1, scx 98, column 28, speed 2, yfix 0xB000, vy 0, onground 1). The shim and window
  patch are not part of the repository and their numbers are repeatability evidence for the game/model pair, not an emulator accuracy claim.

## Lane placement

`cc65-pin` and `scenario-expected` are scheduled (no cc65 needed); `scenario-build` is owner-local (needs the pinned prefix; exits 2 when absent, never skips).
No required-lane row was added, so the required lane count is unchanged and no lane window was run.
