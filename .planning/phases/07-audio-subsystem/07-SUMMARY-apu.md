# Phase 7 standalone APU units: summary (2026-12-02)

Executed 07-01 .. 07-06 as host-free units under `c/apu/` with tests under `tests/apu/`; nothing in `c/core`, the
facade, `sys.[ch]`, `sched.inc` or `tests/core/core_tests.c` was touched, so the PPU worktree merges without conflict
except the append-only shared tables (`checks/inventory.tsv`, `inventory.ids`, `dag.tsv`, `fixtures/LEDGER.tsv`,
`docs/checks.md`, `docs/identifiers.tsv`).

| Plan | Result | Evidence row |
|------|--------|--------------|
| 07-01 G3 spc700 | decision `docs/decisions/G3-ssts-spc700.md`; fetch/select/precondition scripts; 2,048-test sample (670,595 bytes, exactly the proposed count/size), MANIFEST (256 files, 256,000 tests), licence, 3 ledger rows | `ssts-spc700-upstream-pin` (scheduled) |
| 07-02 SPC700 core | all 256 opcodes; 2,048/2,048 pass, ratchet 256 opcodes, no waivers | `spc700-vectors`, `apu-purity`, claim `apu-spc700-001` (L1, component-only profile) |
| 07-03 IPL, ports, timers, ARAM | original 64-byte boot routine; model main-CPU upload protocol; ports, timers, ROM overlay, ARAM map, DSP register passthrough; IPL line enforced | `apu-tests`, `audio-claim-ipl`, claim `apu-map-001` |
| 07-04/05 S-DSP | voices, BRR, ADSR/GAIN, noise, PMON, echo/FIR, mix, mute; original B-spline kernel (NOT the hardware gaussian table) | `dsp-tests`, claim `apu-dsp-001` |
| 07-06 APU-04 | pattern scan for resampling and drift correction with planted control, plus native-rate contract anchor | `apu04-native-rate` |

## Integration still to do (sequential step, touches the machine files)
1. Wire `xkq_core_spc700` + `xkq_core_dsp` into the machine state and scheduler; move the `$F2/$F3` DSP register file
   from `spc700.dsp_reg` into `xkq_core_dsp.reg` (route reads and writes through `xkq_core_dsp_read/write`); connect
   `$2140-$2143` to `xkq_core_spc700_port_write/read`; run the DSP every 32 SMP-clock ticks (1.024 MHz / 32 = 32 kHz).
2. Replace the silent S0 sample-count model with the DSP stream and keep the existing raw 32 kHz S16 stereo interface.
3. Run `scripts/check.sh --lane required` once with the owner's frozen-candidate yes (not done here). The new required
   rows (`apu-purity`, `spc700-vectors`, `apu-tests`, `audio-claim-ipl`, `dsp-tests`, `apu04-native-rate`) are not
   re-measured against `checks/lane-budget.tsv`; each is a small standalone compile, but the budget needs a measured run.
4. Run `checks/ssts-spc700-upstream-pin.sh` after `scripts/ssts-spc700-fetch.sh` in a scheduled window (done once locally here).
5. A PPU/APU handshake program (`PPU-03-apu-handshake.md`) can now be driven through the real boot routine.
