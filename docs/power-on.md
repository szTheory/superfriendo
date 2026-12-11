# Power-on policy `poweron-v1`

Plan 02-02 (COR-04, decisions D-26, D-27, D-13, D-29). The per-element table is `docs/power-on.tsv`; the pinned
streams are `fixtures/seed/golden-v1.tsv`; the code is `c/core/power_on.inc`.

## Policy

The host supplies one 64-bit value when it powers the machine on (`superfriendo_core_sys_power_on(s, seed)`). The core derives
everything that real hardware leaves undefined from that value and from nothing else: no host entropy, no wall clock,
no build-time macro, no default value. The core, the facade, the consumer and the runner have no default seed, the
value is never stored in the machine state, and no test fill override exists in a product path. Two power-ons with the
same value give byte-identical state; a different value gives different WRAM, phase and register bits (a value of 0 is
an ordinary value and does not leave WRAM zero).

Every element has one class in `docs/power-on.tsv`:

| class | meaning |
|-------|---------|
| K | a documented value: written as documented, never derived from the seed, each row cites its source |
| U | documented as undefined: derived from the seed |
| O | not modelled yet: a tag is reserved, no value is produced |

After power-on `clock`, `accesses`, `hold_until` and `stall_total` are 0 for every seed, `memsel` is 0, and the
fourth latch (`latch_cpuint`) is 0 (it is never written in Phase 2). The derived phase (`phase0`) is stored; it is not
added to `clock`.

## Formulas

All integers are unsigned 64-bit with wrapping arithmetic. The text in this section is the only source of the
independent implementation in `tests/core/poweron_ref.c` and of the scratch derivation of the golden file.

- `mix(z)`: `z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9; z = (z ^ (z >> 27)) * 0x94D049BB133111EB; return z ^ (z >> 31)`.
  This is the published splitmix64 finaliser. `GAMMA = 0x9E3779B97F4A7C15`.
  `DOMAIN = 0x706F7765726F6E31` (the ASCII bytes `poweron1`).
- Standard splitmix64 for a state `s0`: output `j` (from 0) is `mix(s0 + (j + 1) * GAMMA)`. Published values: for state
  0 the outputs are `E220A8397B1DCDAF`, `6E789E6AA1B965F4`, `06C45D188009454F`, `F88BB8A8724C81EC`; for state 1234567
  they are 6457827717110365317, 3203168211198807973, 9817491932198370423, 4593380528125082431, 16408922859458223821
  (decimal).
- `region_key(seed, tag) = mix(mix(seed) ^ mix(DOMAIN + tag))`.
- `word(seed, tag, j) = mix(region_key(seed, tag) + (j + 1) * GAMMA)`.
- Byte `i` of a region is `(word(seed, tag, i / 8) >> (8 * (i % 8))) & 0xFF` (little-endian within the word). A region
  depends on `(seed, tag)` and `i` only; its length never changes a byte.
- Tag 1 `wram`: 131072 bytes, byte `i` as above.
- Tag 2 `cpu`: word 0, called `w`: `A` = bits 0-15, `XL` = bits 16-23, `YL` = bits 24-31, `SL` = bits 32-39, `N` = bit 40,
  `V` = bit 41, `Z` = bit 42, `C` = bit 43. The documented values (WDC datasheet 2.25): `D = 0`, `DBR = 0`,
  `PBR = 0`, `SH = $01` (so `S = $0100 | SL`), `XH = YH = 0` (so `X = XL`, `Y = YL`), `E = 1`, `M = X = 1`,
  `D flag = 0`, `I = 1`; therefore `P = N<<7 | V<<6 | $30 | $04 | Z<<1 | C`. `PC = 0`: it is loaded later by the
  reset sequence.
- Tag 3 `phase`: `phase0 = word(seed, 3, 0) mod 357368`. `phase_v = phase0 / 1364` and `phase_h = phase0 % 1364`
  (integer division) are the beam position in master clocks when the reset sequence would begin. 357368 = 262 x 1364 is a
  model constant of `poweron-v1`; it confirms no hardware profile.
- Tag 4 `latches`: word 0: byte 0 is the CPU latch, byte 1 the PPU1 latch, byte 2 the PPU2 latch; byte 3 is computed
  and discarded (the fourth latch stays 0).

Folds used by the golden file (computed by the test code from the state, not by the core): `fold_xor` is the XOR over
`k = 0..16383` of the little-endian 64-bit value at WRAM bytes `8k..8k+7`; `fold_sum` is the sum over
`i = 0..131071` of `(i + 1) * wram[i]` modulo 2^64.

## Regions and tags

Tags are append-only and never renumbered; adding a region changes no earlier region.

| tag | name | state |
|-----|------|-------|
| 1 | `wram` | populated (class U) |
| 2 | `cpu` | populated (class U for A, XL, YL, SL, N, V, Z, C) |
| 3 | `phase` | populated (class U) |
| 4 | `latches` | populated (class U) |
| 5-15 | `vram`, `oam`, `cgram`, `aram`, `dsp`, `smp_dsp_phase`, `sram`, `cpu_div` (and three unnamed) | reserved names, class O, not populated |

Changing any byte a tag produces requires a new policy id (`poweron-v2`); the golden file and the table enter the
identity record in plan 02-14.

The additive `s0-ppu-v1` rows in `power-on.tsv` describe explicit zero defaults
for the narrow renderer's new state. They are not drawn from the `poweron-v1`
seed and are not measurements of console power-on values. The earlier reserved
`vram` and `cgram` rows remain unchanged in `poweron-v1`.

## Run record

The run record (plan 02-14) carries `power_on_policy=poweron-v1`, the seed as 16 lowercase hex digits and a
`seed_source` (`fixed` for the canonical value `0123456789abcdef`). The core never sees `seed_source`.

## What this is not

A model chosen by the project, not a measurement of any console. These are not modelled or not tested:

- real WRAM power-on contents (they vary by model, temperature and history);
- real CPU/PPU/APU clock alignment at power-on (documented only as variable);
- the real power-on values of A, XL, YL, SL and the N, V, Z, C flags (the datasheet says not initialised);
- real PPU registers, VRAM, OAM, CGRAM, APU RAM, DSP and SRAM power-on state;
- warm RESET semantics (which registers keep their value);
- games that depend on a specific power-on pattern;
- the A1Bn power-on value (one source says `$FF`, another leaves it unknown; `docs/power-on.tsv` records the conflict);
- any compatibility or hardware-profile claim (G4 is open).

## Pattern sweep

`checks/seed-sweep.sh` runs an original program from WRAM against 16 committed seeds and, for the canonical seed, four test-only WRAM fills (`00`, `FF`, `55`, `AA`). The program's result bytes, registers and run deltas must remain invariant while the pre-run WRAM folds remain distinct. The scheduled `seed-sweep-wide` row repeats the invariant comparison over 4096 generated seeds by default; `SUPERFRIENDO_SWEEP_N` sets a smaller bounded count for local checks. Under an ideal independent-byte model, 16 random-looking patterns detect a one-byte dependency about 6% of the time, while 4096 make detection very likely. That estimate does not model correlations in the seeded patterns. A sweep cannot prove independence from power-on state or establish hardware behavior.
