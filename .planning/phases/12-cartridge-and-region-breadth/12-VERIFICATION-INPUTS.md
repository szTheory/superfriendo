# Phase 12 verification inputs (for the phase verifier, written by plan 12-07)

Every number below was read from a log, from git or from a file on 2026-12-03, not from memory. Logs live under the git-ignored `build/` of the main tree
(`build/lane12-07/`, `build/standalone12-07/`) and are "read, not reproducible from a clone".

## Candidates

| Name | Commit | What |
|------|--------|------|
| X | `0b590184191c0efd031f15969709e7e2397306a4` (`0b59018`) | required-lane candidate: both claims (committed in `5f173c9`) and the `12-07  150  240` row of `checks/lane-budget.tsv`; measured three times, tree clean at each start |
| F | `b49c094aa0974613f5e8856b4a4995886df358ae` (`b49c094`) | `checks/fuzz-parsers.sh` only (scheduled row; header plant anchored on the LoROM validator) |
| Y | `915bceecf4e84efc45be01f8aee41c1c68b769cd` (`915bcee`) | frozen candidate handed to the verifier: X plus F plus two docs commits (`docs/checks.md`: the final lane section and a 21.85 s margin correction); `git diff --name-only 0b59018 915bcee` = `checks/fuzz-parsers.sh`, `docs/checks.md` |
| Phase 11 close for comparison | `753297c` | `git diff --stat 753297c -- checks/mutants.tsv profiles/` prints nothing; `git diff 753297c -- fixtures/LEDGER.tsv` adds exactly five rows (`cart-diag-source`, `cart-hirom-pass`, `cart-hirom-fail`, `cart-sram-pass`, `cart-sram-fail`) |

Exclusion clone: `/private/tmp/claude-501/-Users-USER-projects-superfriendo/859dab62-c5d0-4f4e-a54b-faab35300d9d/scratchpad/xkq-verify12.dRGxCZ/clone` (one commit `729ee44`);
withheld bundle `.../xkq-verify12.dRGxCZ/withheld` (122 files); brief `.planning/phases/12-cartridge-and-region-breadth/12-VERIFIER-BRIEF.md`; the verifier is NOT run by plan 12-07.

## Required lane windows (local, `scripts/lane-budget.sh --plan 12-07`, one at a time, at least 150 s apart, each started at 1-minute load at most 6)

| Run | Candidate | Real s | Mode | Load1 at start | Result | Start (UTC) |
|-----|-----------|-------:|------|---------------:|--------|-------------|
| 1 | 0b59018 | 126.76 | idle | 3.53 | PASS 52/52, 52 controls | 05:39:58 |
| 2 | 0b59018 | 128.15 | idle | 3.70 | PASS 52/52, 52 controls | 05:44:50 |
| 3 | 0b59018 | 126.36 | idle | 3.06 | PASS 52/52, 52 controls | 05:49:28 |

Median 126.76 s. B12m = 132.26 s (median of the three idle baseline runs 168.75, 132.26, 132.12 of plan 12-01). Target B12m + 6.0 s = 138.26 s. Median minus B12m = -5.50 s. Slowest run 128.15 s against the 150 s
idle ceiling (margin 21.85 s). No run discarded. Ceilings 150 s idle and 240 s loaded unchanged (`checks/lane-budget.tsv`), no timeout edited.
Row seconds (three runs): core-tests 25/25/25, core-mutants 72/72/71, s0-replay 11/11/11, check-ledger 7/7/7, s0-source 4/4/4, consumer-ctest 6/7/7. Row medians of B12m: 26, 76, 10, 7, 5, 8.
Cumulative attributed additions (plans 12-02 to 12-05, standalone process time): 0.6, 0.7, 0.7, 1.7 = 3.7 s against the plan figure 5.0 s and the target 6.0 s; plans 12-01, 12-06 and 12-07 add 0 s.
Both claims appear in `claim-summary.txt` of each run (`claim cart-hirom-001 rung=L0/diagnostic ...`, `claim cart-sram-001 ...`), claim-checked in the same run.

## Standalone results on the final tree (logs `build/standalone12-07/`; the first sweep started at load 7.8, so seconds are loaded)

| Run | Seconds | Result |
|-----|--------:|--------|
| `core-mutants.sh --exclude-prefix cart.,sram.` | 61 | `91 mutant(s) each detected by exactly its declared cases excluded=24` (11 `cart.` + 13 `sram.` lines of `checks/core-tests.expected`) |
| `fuzz-parsers.sh` | 18 | `FUZZ-OK rec` 300000, `header` 60000, `facade` 8000 at seed 20261202 |
| `fuzz-parsers.sh --control` | 3 (before fix F: exit 2, `ENV: plant text found 2 times in c/core/sys.c`), 21 (after F: exit 1) | after F `FAIL-REASON: fuzz.planted-oob`, rec and header plants abort under AddressSanitizer |
| `fuzz-parsers.sh --target snapshot` | 23 | `FUZZ-OK snap` 2000 inputs |
| `fuzz-parsers.sh --control --target snapshot` | 33 | exit 1, `FAIL-REASON: fuzz.planted-oob`, reach gate fired, clean run passed |

Declared-unreached ids are live: REACH counts 0 for `snes.mapping-profile-mismatch` and `snes.sram-type-mismatch` (header and facade targets) and `snapshot.sram-unsupported` (snapshot target); the gate fails a declared id that is reached.
The two Phase 12 sweeps (`checks/mutants-hirom.tsv` 8 rows and `checks/mutants-sram.tsv` 8 rows, each plus `none`) were not rerun in this plan: `git diff --name-only 912ff01..HEAD -- c tests/core checks/core-mutants.sh checks/mutants-hirom.tsv checks/mutants-sram.tsv` lists nothing;
the plan 12-06 results stand (7 s each, `8 mutant(s) each detected by exactly its declared cases`, controls `MUTANT none survived`).
core-tests: 249 cases (`list.out` and `executed.names` 249 lines each; 225 at the Phase 11 close plus 24). Cheap gates at X: inventory-lint, check-names (`symbols=81 header_ids=49`), claim-lint, claims-report --check (17 claim sections),
bash32-compat, lane-accounting selftest, refusal-twin, s0-profile, core-mutants preflight (91, `excluded=24`), fuzz preflight, check-rights --history (`clean files=721 blobs=1865`; 1866 after F), facade-imports, core-purity, wasm-core-object: all pass.

## Evidence map

**CRT-01 (HiROM `s0-ntsc-hirom`, core and facade only).**
- Registry rows and ruling order: `docs/checks.md` "Phase 12 HiROM core" (refusal ids in order, `xkq_create`/`xkq_load`, `XKQ_SUPPORTED_PROFILES`); case `create-cart-profiles` in `s0-replay`.
- Three-source record: `docs/cart-map-sources.md` (17 rows; verdicts agree, two-source, one-source, no-source; none DISAGREE).
- HiROM core: `c/core/bus.inc` (one expression `((bank & 0x3F) << 16) | off16` masked by size minus one), `c/core/sys.c` (`snes_validate_hirom`).
- Validate twins: `cart.hirom-validate-accept`, `cart.hirom-twin-diff`; ExHiROM (`$25`, `$35`) refused as `snes.mapping-unsupported`.
- Peek tables: `cart.hirom-peek-table`, `cart.hirom-peek-128k`, `cart.lorom-map-unchanged`; LoROM pin `cart.lorom-validate-pin` (49 hand-patched images).
- Guests: `tools/gen-cart.c` with `fixtures/s0/diag-cart.spec`; images `diag-hirom-pass.sfc` and `diag-hirom-fail.sfc` (131072 bytes; sha256 `86dc8fce0b87...` and `a7ce668d4bd2...`); core cases `cart.hirom-guest-pass`, `cart.hirom-guest-fail`; contract cases `hirom-guest-pass`, `hirom-guest-fail`, `hirom-under-lorom` and the control `hirom-guest-wrong-expectation-control` in `s0-replay`; ledger rows bound by `check-ledger`.
- Mutant table: `checks/mutants-hirom.tsv`, rows hirom-bank-shift, hirom-bank-mask, hirom-selector, hirom-header-offset, hirom-31-accept, exhirom-accept, ambiguity-drop, profile-mismatch-drop (declared sets of 7, 1, 7, 12, 1, 1, 1, 2 cases); scheduled row `core-mutants-hirom`, not cited.
- Claim: `claims/cart-hirom-001.claim` (statement 188 bytes, L0, diagnostic-only, evidence core-tests, s0-replay, check-ledger).

**CRT-02 (LoROM battery SRAM `s0-ntsc-lorom-sram`, core and facade only).**
- Window: banks `$70-$7D` and `$F0-$FF` at `$0000-$7FFF`, helper `bus_snes_sram_index` asked before the ROM helper; cases `sram.window-tracer`, `sram.window-map`, `sram.no-sram-regression`, `sram.zero-fill-reload`.
- Validator pairs: `sram.validate-pairs` (cartridge type `$00`/`$02` against RAM size byte 0 / 1 to 5; `snes.cartridge-unsupported`, `snes.sram-unsupported`, `snes.sram-type-mismatch`).
- Format and refusals: `c/core/sram.inc`; `sram.crc-vector` (CRC-32C check values `0xE3069283`, `0x8A9136AA`, `0x62A8AB43`), `sram.export-import-identity`, `sram.import-refusals`; facade `sram-wrong-size-files` (lengths 0, 51, 52, 2099, 2101 and 4148 are `sram.length`; headers 4096 and 3000 are `sram.size`; flips are `sram.crc`; NULL bytes INVALID_ARGUMENT).
- Import gate: `sram.import-gate`, facade `sram-facade-status`.
- Guests and controls: `diag-sram-pass.sfc` and `diag-sram-fail.sfc` (32768 bytes; sha256 `19d0d6f5a67b...` and `b25894554f14...`); core cases `sram.guest-power-cycle`, `sram.guest-fail`, `sram.guest-controls`; contract cases `sram-power-cycle`, `sram-reload-same-machine`, `sram-no-import`, `sram-flipped-byte`, `sram-fail-twin` and the controls `sram-power-cycle-wrong-expectation-control`, `sram-wrong-size-files-wrong-id-control`.
- Snapshot refusal: `sram.snapshot-predicate`, facade `sram-snapshot-refused` (`snapshot.sram-unsupported`).
- Mutant table: `checks/mutants-sram.tsv`, rows sram-bank-bound, sram-index-mask, sram-write-dropped, sram-f0-alias, sram-size-shift, sram-type-mismatch, sram-import-size, sram-zero-fill (declared sets of 4, 5, 7, 5, 10, 1, 1, 2 cases); scheduled row `core-mutants-sram`, not cited.
- Claim: `claims/cart-sram-001.claim` (statement 189 bytes, L0, diagnostic-only, same three evidence rows).

**REG-01 (PAL):** stopped at the source gate; reason in the brief and in `.planning/REQUIREMENTS.md`; no PAL profile id, region value, registry row, claim or code exists (`grep -li '\bpal\b'` over `profiles/`, `claims/`, `include/` and `c/` finds only the sprite palette variable in `c/core/sys.c`).

## Hand-derived versus generated expectations

Hand-derived (literals written from the three-source record and the hand arithmetic, before or independent of the code): the HiROM peek-table rows and the 128 KiB mirror rows; the ExHiROM and refusal-order pairs; the SRAM index arithmetic and the file layout offsets (2100 and 32820 bytes);
the CRC-32C check values; the SRAM guest sum `0xFC00` (255 * 256 / 2 = 32640 per block, eight blocks 261120 = `0x3FC00`); the twin's three differing bytes at `0x025F`, `0x7FDC`, `0x7FDE`; each mutant's declared set (committed in `364b39b` and `ab9df10` before the sweeps that include the row).
Generated (reproducible, ledger-bound, never committed): the four guest images by `tools/gen-cart.c` through `scripts/gen-cart.sh` (spec re-pinned in one commit with the generated rows; the generator audits alias and the pass-sum literal independently, `gen-cart.sh --selftest` proves three sabotage cases);
the SRAM export bytes (their payload and trailer are compared with an independent pattern function and an independent CRC-32C written in the test, not the core's).

## Declared limits, quoted from the claims

`cart-hirom-001`: no hardware observation of cartridge decode (hand-derived from public wiring; the mirror of `$C0-$FD` at `$40-$7D` rests on two community statements, the bank-bit rule on one pin statement, the size mirroring on two statements, ROM size codes below `09H` on two community sources);
a model self-consistency statement (L0) for the candidate profile `s0-ntsc-hirom`, not G4-confirmed, no profile record; ExHiROM and images above 4 MiB refused, only map bytes `21H` and `31H`, FastROM timing effects not modelled;
HiROM RAM and battery saves not modelled (refused as `snes.sram-unsupported`), coprocessors refused; no runner, recordings, package, snapshots or WASI; guests show self-consistency for the tag addresses read; the mutant table is scheduled and not cited, the `$31` predicate has no decoy case.
`cart-sram-001`: no battery hardware behaviour (retention, brown-out, write protection, wear); one placement convention (rows 14 to 16 of the three-source record, weak or community-sourced), blank-is-zero a model convention; candidate profile `s0-ntsc-lorom-sram` not G4-confirmed;
cartridge-row timing is the model's; only 2 to 32 KiB with type `00H`/`02H`; a power cycle is a new machine plus an import before the first advance, reset and power-loss timing not modelled; SRAM bytes are outside `write_state` (digests and the trace tool cannot see them);
snapshots of battery machines refused (not a save-state claim); `xkq-sram-v1` experimental, CRC-32C accidental-damage only, no `.srm` interchange; no runner or WASI support; the mutant table is scheduled and not cited.

## Defect found and fixed in this plan

`fuzz-parsers.sh --control` (scheduled row `fuzz-recording-parser` control) exited 2 on Y's ancestors since plan 12-02 (the HiROM validator repeated the guard line the header plant edits); fixed in `b49c094` (`plant_after`, anchored on `snes_validate_lorom`). No required row was affected. A preflight of the plant texts is not added (a possible follow-up).

## Exact owner items (non-blocking)

(a) Optional: accept two cross-checked community sources (fullsnes, SNESdev wiki) for a diagnostic-only PAL model-assumption slice. Default: PAL stays stopped (REG-01 stays v2) if no answer.
(b) The Phase 11 WASM window ask is regenerated after Phase 12 closes on a post-Phase-12 frozen hash (`scripts/wasm-window-ask.sh`); any earlier "yes" for a Phase 11 hash lapses because Phase 12 changed the tree. It is NOT asked here.
Standing local-lane approval (`docs/decisions/standing-local-lane-approval-2026-12-02.md`) runs through the close of Phase 12 and then lapses unless renewed. G6, G7, G10, G11 remain open and untouched.
