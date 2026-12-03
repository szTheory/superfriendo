# Phase 12 (Cartridge and Region Breadth) independent verification

Verifier: fresh-context gsd-verifier. Candidate: `915bcee` (frozen export, one commit `729ee44`). Written 2026-12-03.

**Independence here means context freshness only.** Same model family, same repository conventions, same checkers. This verifier had not read the plans, discussion memos or earlier reports before Part A. It is not an independent organisation, tool or hardware check. The clone is a single commit: history-based checks (`check-rights --history`: `RIGHTS clean files=599 blobs=0`) scan one commit and are not an independent review of history, and "unchanged since Phase 11" cannot be proven by diff (see A4).

**Read, not reproduced:** the lane timings (three idle windows, B12m baseline, cumulative accounting), anything in git-ignored `build/` of the author's tree, any hardware observation (there is none; every claim here is about the model), the PAL source gate (the Nintendo manual is not in this verifier's hands and fetching third-party material is forbidden), the claim that Y differs from X by two files only.

**Network:** forbidden by the brief (no third-party fetch). The blind HiROM table below is therefore derived from the verifier's recall of the public HiROM wiring description, not re-fetched. That limits the blind check: if the recalled wiring is wrong in a way the repository shares, the check would not see it. `docs/cart-map-sources.md` was read only AFTER the table and the harness results existed.

# PART A (clone alone, written before the withheld bundle was opened)

## A1. Blind HiROM table (derived before reading `tools/gen-cart.c`, `tests/core/cart_cases.h`, `c/core/bus.inc`)

Derived rule for an image of size S (power of two, 64 KiB to 4 MiB), `mask = S-1`:
- banks `$C0-$FF`, any offset: ROM index `(((bank & $3F) << 16) | off) & mask`.
- banks `$40-$7D`: same function (bit 7 and bit 6 do not reach the ROM; `$40-$7D` mirrors `$C0-$FD`; `$7E/$7F` are work RAM).
- banks `$00-$3F` and `$80-$BF`, offsets `$8000-$FFFF`: ROM index `(((bank & $3F) << 16) | off) & mask` (full 64 KiB bank layout: `$00:8000` is file offset `$008000`, not `$000000`).
- banks `$00-$3F` and `$80-$BF`, offsets `$0000-$7FFF`: system area, not ROM (WRAM mirror, I/O, `$6000-$7FFF` unmapped because HiROM here has no RAM).
- `$7E:0000-$7F:FFFF`: work RAM, not ROM.

| # | CPU address | S | expected | core (peek, driven mask `$FF`) |
|--:|-------------|---|----------|------|
| 1 | `$C0:0000` | 4 MiB | `0x000000` | agree |
| 2 | `$C0:FFFF` | 4 MiB | `0x00FFFF` | agree |
| 3 | `$C1:0000` | 4 MiB | `0x010000` | agree |
| 4 | `$FF:FFFF` | 4 MiB | `0x3FFFFF` | agree |
| 5 | `$FE:8000` | 4 MiB | `0x3E8000` | agree |
| 6 | `$40:0000` | 4 MiB | `0x000000` | agree |
| 7 | `$7D:FFFF` | 4 MiB | `0x3DFFFF` | agree |
| 8 | `$60:0000` | 4 MiB | `0x200000` | agree |
| 9 | `$7E:0000` | 4 MiB | WRAM | agree (identical under two different ROMs) |
| 10 | `$7F:FFFF` | 4 MiB | WRAM | agree |
| 11 | `$00:8000` | 4 MiB | `0x008000` | agree |
| 12 | `$00:FFFF` | 4 MiB | `0x00FFFF` | agree |
| 13 | `$3F:8000` | 4 MiB | `0x3F8000` | agree |
| 14 | `$80:8000` | 4 MiB | `0x008000` | agree |
| 15 | `$BF:FFFF` | 4 MiB | `0x3FFFFF` | agree |
| 16 | `$00:0000` | 4 MiB | not ROM (WRAM mirror) | agree |
| 17 | `$00:7FFF` | 4 MiB | not ROM | agree |
| 18 | `$3F:7FFF` | 4 MiB | not ROM | agree |
| 19 | `$80:2100` | 4 MiB | not ROM (register) | agree |
| 20 | `$BF:6000` | 4 MiB | not ROM (no HiROM RAM here; open bus, driven mask 0) | agree |
| 21 | `$C2:0000` | 128 KiB | `0x000000` | agree |
| 22 | `$C3:1234` | 128 KiB | `0x011234` | agree |
| 23 | `$FF:FFFF` | 128 KiB | `0x01FFFF` | agree |
| 24 | `$E0:0000` | 2 MiB | `0x000000` | agree |
| 25 | `$FF:FFFF` | 2 MiB | `0x1FFFFF` | agree |
| 26 | `$7D:0000` | 1 MiB | `0x0D0000` | agree |
| 27 | `$00:8000` | 128 KiB | `0x008000` | agree |
| 28 | `$02:8000` | 128 KiB | `0x008000` | agree |
| 29/30 | `$C5:ABCD` and `$45:ABCD` (bank bit 7 / bit 6) | 4 MiB | both `0x05ABCD` | agree |

Method: scratch C program (`work/hirom_blind.c`) linked against the real `c/core/sys.c` (`xkq_core_snes_power_on_cart(..., mapping 1, 0)`, then `xkq_core_bus_peek`). Images are xorshift-random (so a wrong index matches with probability 1/256), valid HiROM header (map `$21`). Exhaustive differential over all 256 banks x about 700 offsets (boundaries `0-7`, `$FFF8-$FFFF`, `$7FF8-$8007`, `$8000-$8007`, plus random) x seven sizes (64 KiB to 4 MiB): **930,027 ROM rows, 0 disagreements; 324,373 not-ROM rows, 0 depend on ROM content** (compared against a second image with all bytes different). Rows the manual is silent on (`$40-$7D`, bank bits 6/7, smaller images, `$6000-$7FFF`) also agree with the recalled convention. Result: **no disagreement between the blind table and the core**. Not asserted by this table: unmapped-read value (open bus latch) and access cost.

## A2. Blind SRAM files and refusal order (derived from the format text of `docs/checks.md` "Phase 12 battery SRAM" alone)

Own CRC-32C (bitwise, polynomial `0x82F63B78`, in `work/sram_blind.c`; not the repository helper). Real facade (`c/facade/facade.c` + core, hosted build), profile `s0-ntsc-lorom-sram`, 64 KiB LoROM image, type `$02`, RAM size byte 1 (N = 2048, file 2100 bytes). Machine state of every refused case compared (export + 128 KiB WRAM) with an untouched twin, and a second program advanced both 300,000 units and compared progress, video, WRAM and export.

Result lines (all agreed with the text; `unchanged=1` = envelope equal to the twin):
- valid file: OK; export equals the file byte for byte for N = 2 KiB, 4 KiB, 8 KiB, 16 KiB, 32 KiB (need 2100, 4148, 8244, 16436, 32820); BUFFER_TOO_SMALL with capacity-1.
- length: sizes 0, 51, 52 (trailer-only with valid CRC), 2099, 2101, 2099-with-moved-trailer: `sram.length`.
- `sram.crc`: flipped trailer bit, flipped payload byte with old trailer, magic edit without reseal.
- `sram.magic` (byte 0, byte 3), `sram.version` (2 and 0), `sram.header` (49, and a high byte set), `sram.profile` (first byte, last char, non-zero byte at 12+18 and at 12+23, shorter id `s0-ntsc-lorom`), `sram.size` (4096, 0, 2048+0x10000), `sram.content` (low and high CRC bits), `sram.reserved` (bytes 5, 7, 44, 47): all with my own reseal, all correct id.
- Order pairs (both faults present, resealed): crc>magic, length>crc, magic>version, version>header, header>profile, profile>size, size>content, content>reserved: all as the text.
- Payload edit with resealed CRC: accepted (correct per text; CRC is not identity).
- File of ROM A into a machine with ROM B (same size): `sram.content`. Cartridge without RAM under the battery profile: `sram.unsupported`, export UNSUPPORTED. Import before load BAD_STATE; after `advance(1000)` BAD_STATE with the refusal id untouched (a sentinel pointer stayed); `xkq_advance(0)` is INVALID_ARGUMENT (no time moves) so the gate cannot be probed with a zero advance.
- Refusal leaves the machine unchanged: 8 refusal kinds then 300,000-unit advance, progress/video/WRAM/export equal to a twin that never saw the file: all 8 equal.
- Snapshot: `xkq_snapshot` on an SRAM machine returns UNSUPPORTED with `*needed` untouched (99 stayed); `xkq_restore` returns `snapshot.sram-unsupported`.
- Facade edge: `xkq_sram_import(m, NULL, 2100, &id)` is INVALID_ARGUMENT (the contract pins it, see A3); `docs/checks.md` says a NULL buffer is `sram.length`, which holds at the core only.

**No disagreement with the text.** The brief's guest question (does the guest compare every cell?) was probed on the repo's own generated guest (`diag-sram-pass.sfc`) with my own file: swapped cells 1 and 2 (sum preserved) -> `0xDEAD`, failure bits `0x0004`; +1/-1 in cells 5/6 -> `0xDEAD`, `0x0004`; cell 0 = blank value -> `0x0001`; cell 0 = other tag -> `0x0010`; last cell wrong -> `0x0006`; good file -> `0x600D`, kind 2, sum `0xFC00`. So the 16-bit sum is not the only check: per-cell compare exists and fails for the right reason.

## A3. Mutants (own, in scratch copies; the shipped 16 rows were also swept)

Command shape: `/bin/bash checks/core-mutants.sh --table <my table> --expect N` (full sweep of all 249 cases per mutant, mutants applied to temp copies; the clone was never edited: `git status --porcelain` 0 lines). My declared sets were deliberately minimal guesses; "mismatch" below means the observed set is larger than my guess, which is not a survivor.

Shipped tables, standalone: `core-mutants.sh --table checks/mutants-hirom.tsv --expect 8 --id hirom-bank-shift` -> `8 mutant(s) each detected by exactly its declared cases`; the SRAM table likewise; both `--control` runs exit 1 with `MUTANT none survived` and `FAIL-REASON: mutants.survived` (the survival control works); the required sweep `core-mutants.sh --exclude-prefix cart.,sram.` standalone: `core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=24`, rc 0.

Own HiROM mutants (12 rows; `x-h-*`):

| id | edit | outcome |
|----|------|---------|
| x-h-c0-low | `bank >= 0xC0` -> `0xC1` (no ROM at `$C0:0000-7FFF`) | detected: cart.hirom-guest-fail/pass, s0.rom-boundaries |
| **x-h-7d-low** | `bank <= 0x7D` -> `0x7C` (no ROM at `$7D:0000-7FFF`) | **SURVIVED all 249 cases**; not equivalent (my blind harness reports `$7D:0000` peek `00097` vs ROM) |
| x-h-40-low | `bank >= 0x40` -> `0x41` | detected: guests, peek-table, s0.rom-boundaries |
| x-h-mask-1 | size mask `byte_count - 1` -> `- 2` | detected by 45 cases (shared line; segfaults in some mutant runs counted as kills) |
| x-h-region | HiROM region read from `+0x1A` instead of `+0x19` | detected (9 cases) |
| x-h-trunc | HiROM `byte_count < 0x10000` -> `< 0x8000` | detected: cart.hirom-validate-accept only |
| x-h-resetoff | reset word read from `+0x3D` | detected (12 cases) |
| **x-h-wram7f** | `bank == 0x7E || bank == 0x7F` -> `bank == 0x7E` (ROM may answer in WRAM bank `$7F`) | **SURVIVED all 249 cases**; not equivalent (my blind harness: `$7F:FFFF` peek depends on ROM content). Shared line of the LoROM and HiROM paths. |
| x-h-snaprefusal | `mapping != 0` -> `mapping > 1` | detected: cart.snapshot-gate, sram.snapshot-predicate |
| x-h-exhirom35 | drop `$25` from the ExHiROM refusal | detected: cart.hirom-validate-accept |
| x-h-sramrefuse | HiROM `$FFD8 != 0` -> `> 5` | detected: cart.hirom-validate-accept |
| none | comment only | survived (control, as designed) |

Own SRAM mutants (12 rows; `x-s-*`):

| id | edit | outcome |
|----|------|---------|
| x-s-clock | import gate `clock != 0` -> `> 100000` | detected: sram.import-gate |
| **x-s-version** | `version != 1` -> `> 1` (version 0 accepted) | **SURVIVED**; the real code refuses version 0 (my blind probe: `sram.version`), but no case tests version below 1 |
| x-s-reserved-hi | reserved word compared with mask `0x00FFFFFF` (byte 47 ignored) | detected: sram.import-refusals |
| x-s-profile-bound | profile compare loop 24 -> 18 bytes | detected: sram.import-refusals |
| x-s-len52-equiv | `size < 52` -> `< 48` | survived; **equivalent, re-derived**: any size below 52 is also not `48 + N + 4` (N >= 2048), so the next line returns the same `sram.length` |
| x-s-off8000 | window offset bound `>= 0x8000` -> `> 0x8000` | detected: sram.window-map, sram.window-tracer |
| x-s-bank70 | lower bank `< 0x70` -> `< 0x71` | detected (7 cases) |
| x-s-bankFF | bank `$FF` excluded from the window | detected (guests, window-map) |
| x-s-sizeupper | size byte bound `> 5` -> `> 6` | detected: sram.validate-pairs |
| x-s-contentcrc-export | `^ 0u` (no-op control) | survived; **equivalent by construction** |
| x-s-snaprefusal | snapshot refusal on `sram_size` instead of `sram_allowed` | detected: sram.snapshot-predicate |
| x-s-exportcap | export capacity test `+ 4` | detected: sram.export-import-identity |
| none | comment only | survived (control) |

Facade mutants (a scratch copy of the whole clone, `checks/s0-replay.sh` run on each; the core sweeps do not touch `c/facade`):

| id | edit | outcome |
|----|------|---------|
| F1 | remove the `gate == 2` -> BAD_STATE line | detected: `import after the first advance: returned UNSUPPORTED, expected BAD_STATE` |
| F2 | remove the snapshot refusal before the size query | detected: `HiROM snapshot size query was not UNSUPPORTED with *needed untouched` |
| F3 | export `capacity < total` -> `capacity + 1 < total` | detected: `battery export with a short buffer was not BUFFER_TOO_SMALL` |
| F4 | import NULL-bytes guard removed | detected: `import with NULL bytes was not INVALID_ARGUMENT with the id untouched` |

Survivors summary: two real survivors in the HiROM area (`$7D` low half, `$7F` work-RAM guard) and one in SRAM (version 0), plus two equivalent rows. Detail in findings F-A1 to F-A3.

## A4. G4 and LoROM unchanged

- `profiles/s0-ntsc-lorom.profile`, `checks/s0-profile.sh`, `tools/gen-s0.c`, `scripts/gen-s0.sh`, `fixtures/s0/diag-s0.spec`: none mentions HiROM, gen-cart or the battery profile (grep); the profile still says `cartridge_mapping=LoROM`, `sram=none`, `owner_confirmed=G4:2026-12-02`; `s0-profile.sh` and `check-ledger.sh` pass (`LEDGER clean rows=53`); the six `s0-*` ledger rows exist. **Cannot compare with Phase 11 text or history**: one-commit export, no earlier byte of these files to diff.
- LoROM acceptance set: my own differential (`work/lorom_diff.c`): 400,000 random images (sizes 0, 1, 100, 32767, 32768, +512 variants, 65536, 98304, 128 KiB, 256 KiB, 4 MiB and over-cap, valid/invalid map bytes `$20/$30/$21/$25/$31/$35/random`, types 0-5, RAM bytes 0-7, regions 0/1/2/`FF`, complement/checksum pairs, reset vectors, declared sizes, second header at `$FFC0`, copier prefix, non-power-of-two) through `xkq_core_snes_validate`, `xkq_core_snes_validate_cart(...,0,0)`, `(…,0,1)` and `(…,1,0/1)` against an oracle I wrote in different structure from the documented rules (refusal order, ids). **0 disagreements; the wrapper and the (0,0) entry always agree.** Limit: the oracle's order was read from the validator comments and `docs/checks.md` (no separate Phase 11 text exists in the kept files), so it proves self-consistency and a hand-checked reading of the order, not equality with Phase 11 code. `cart.lorom-validate-pin` (49 images) passes.
- A cartridge with RAM under `s0-ntsc-lorom` is still refused (`snes.cartridge-unsupported` / `snes.sram-unsupported`; covered by my differential sram=0 rows).

## A5. Vacuous-evidence hunt

- HiROM guest: spec literals are hand-written (`fixtures/s0/diag-cart.spec`: markers, tags `a1..a4`, none equal the fill `0x55`; the 12 reads and the twin override are literals); the generator audit checks alias alternatives. Flipping a literal in `tests/core/cart_cases.h` (peek-table row 3 file offset) failed the case by its own alias audit (`row 2 alias alternative 2 reads the expected byte at +0`): right case, slightly different reason than "peek mismatch". Flipping `read_03_marker` in the spec: `check-ledger` fails (`ledger.hash`, `ledger.source-changed`, `ledger.nonrepro`, 9 findings); a fresh `core-tests` then stops in the generator (`fail twin expectation must differ from the pass expectation`). Flipping `sg_sum_pass` and re-running `core-tests` in a tree that already had images PASSED (rc 0) because core-tests and s0-replay reuse the ledger-pinned images already in `build/check/work`; only `check-ledger` ties spec to image. By design, but it means the guest cases alone do not follow a spec edit. Contract ASSERT flip (`import after the first advance` expects UNSUPPORTED): `s0-replay` fails `returned BAD_STATE, expected UNSUPPORTED`.
- SRAM guest: not sum-only (A2 probe).
- Mirror cells: guest reads `$70:0800+k`, `$7D:0000+k`, `$F0:0000+k`, `$FF:0000+k` against cell k; with the window absent those would read ROM mirrors; killed by sram-index-mask/f0-alias/bank-bound mutants.
- HiROM guest alias under a wrong map: reads 0 and 1 (`$C0:0100`, `$40:0100`) read the same tag under the LoROM formula (index `0x100` either way); reads 2 to 11 distinguish. Acceptable, the alias audit documents the pairs.
- Existing HiROM peek table has no row for `$7E/$7F` ROM-vs-WRAM and none for the low half of `$7D` (findings F-A1, F-A2).

## A6. Import gate and snapshot refusal

- Import is refused after any advance (BAD_STATE, id untouched), with a different cartridge (`sram.content`), profile id (`sram.profile`), size (`sram.size` or `sram.length`), after a valid-CRC edited header (each field), before load (BAD_STATE), on L0/lorom/hirom/no-RAM cartridges (`sram.unsupported`). The sole accepted-after-import-window cases are before the first advance and with a valid file.
- Snapshot of an SRAM or HiROM machine: `xkq_snapshot` UNSUPPORTED before the size query; `xkq_restore` returns `snapshot.sram-unsupported` / `snapshot.profile`.
- **SRAM visibility:** the state serialisation excludes `cart.sram` (envelope tail). But the bus trace records values: with `work/trace_sram.c`, a write of `$AB` to `$70:0000` then a read gives `xkq_core_snes_trace_read` `w1 = 0x00ff01ab` against `0x00ff0100` on a twin that wrote 0. So `claims/cart-sram-001.claim` not_tested line 5 ("the state digests, the replay digests and the trace/diff tool cannot see cartridge RAM") is overstated for the trace/diff tool: it sees the values of the cells the guest touches (finding F-A3).

## A7. Claims

Read in full. `claim-lint` clean; `claims-report --check`: `17 claim sections match`; `claim-check` with a synthetic results file (core-tests, s0-replay, check-ledger PASS): `CLAIM cart-hirom-001 rung=L0 profile=diagnostic-only not_tested=7`, `CLAIM cart-sram-001 ... not_tested=8`, no finding on either (other claims' findings come from the synthetic file). Standalone `claim-check.sh` exits 2 (`ENV: CHECK_RESULTS is unset`): a PASS record only exists in a lane run, so claim evidence cannot be reproduced standalone (read, not reproduced).
Probes: widened `cart-hirom-001` statement with `, fully compatible with commercial games` and `, cycle-accurate`: `claim-lint` `lint.banned`; with `, matching real hardware`: **`claim-lint` stays clean** (lexical tripwire gap, not Phase-12-specific) but `claims-report --check` fails `claims.report-drift` for each widening. Adding a scheduled row (`core-mutants-hirom`) as evidence with a synthetic PASS: `claim-check` accepts structurally (nothing but the absence of a PASS record in a required lane stops it).
Wording: both claims cite only `core-tests`, `s0-replay`, `check-ledger`; no mutant/fuzz row. Each statement is a model self-consistency statement; hardware words occur only in negations. Source rows are stated honestly: `cart-hirom-001` names the two-source `$40-$7D` mirror, the one-source bank mask, the two-statement small-image mirror and the size codes below `09H`; `cart-sram-001` names rows 14 to 16 and blank-is-zero. Issues: (1) the trace statement above; (2) "only RAM sizes of 2 to 32 KiB (header codes 1 to 5) with cartridge type 00H or 02H are accepted" is imprecise: type `$00` is accepted only with size 0, type `$02` with 1 to 5; `$01` and other types refused (code: `rom[7FD6]==0` must equal `rom[7FD8]==0`); (3) `cart-sram-001` does not carry the RAM size codes 2 and 4 (no manual entry, row 11c) in its `not_tested` list although rows 11b/11c are two-source (the claim does list the placement rows). Not found: any claim sentence implying hardware observation.

## A8. Lane and ruling

`checks/mutants.tsv`: 91 mutant rows plus `none` plus header (93 non-comment lines), `EXPECT_MUTANTS=91` in `checks/core-mutants.sh:119`; `checks/inventory.tsv` required row `core-mutants` runs `--exclude-prefix cart.,sram.`; `checks/lane-budget.tsv`: every row from `11-08` to `12-07` is `150 240` (idle 150 s, loaded 240 s); no ceiling raised in the kept file. Required sweep run standalone: rc 0, `91 mutant(s) each detected by exactly its declared cases excluded=24`. Final lane accounting (`docs/checks.md`, "Phase 12 final lane..."): arithmetic checks out (median 126.76 - B12m 132.26 = -5.50; 150 - 128.15 = 21.85; 0.6+0.7+0.7+1.7 = 3.7). Fairness: three runs on one candidate inside 1.8 s (126.36 to 128.15) compared with a baseline that carries a stated 36 s spread: a median "below the baseline" is the weakest evidence offered and the author says so; the attributed additions (3.7 s of process time, summed from per-plan standalone readings) are the sounder estimate and are stated as such. I read it as honest; I did not reproduce it (forbidden to run a lane). The first sweep of the final standalone block ran at load 7.8 and is labelled loaded.

## A9. The fuzz control fix

`plant_after` anchors on `static const char *snes_validate_lorom(` (found exactly once, definition at `c/core/sys.c:401`); the HiROM validator is defined before it (line 355), so the first `if (byte_count < XKQ_SNES_ROM_MIN_BYTES) return "snes.size-too-small";` AFTER the anchor is the LoROM validator's, which is the one the fuzz driver reaches (`s0-ntsc-lorom` only). The second plant (`0x7FC0u > byte_count ...`) is unique to LoROM. Own runs (scratch copies, background):
- Author control, `checks/fuzz-parsers.sh --control` in a fresh copy: exit 1, `FAIL-REASON: fuzz.planted-oob` (both plants abort under AddressSanitizer).
- My own defect in the LoROM header guard (remove both the minimum-size and the header-truncated guard in `snes_validate_lorom`) then the DEFAULT `fuzz-parsers.sh`: exit 1, `ERROR: AddressSanitizer: heap-buffer-overflow`, `FAIL-REASON: fuzz.sanitizer-abort target header` (seen by the default target).
- My own defect in the HiROM header guard (remove the HiROM minimum-size and `< 0x10000` header-truncated guards): the DEFAULT `fuzz-parsers.sh` exits **0** (`FUZZ-OK rec`, `header`, `facade`); **the default fuzz target cannot see HiROM validator defects**, as the allowlist's declared-unreached ids say. Documented, scheduled, not cited by any claim (finding F-A5).

## A10. Housekeeping

`REQUIREMENTS.md` rows 103/104 and the traceability rows 221/222: CRT-01 and CRT-02 `[ ]` / `Pending`, narrowed wording matches the brief; REG-01 line 129: STOPPED at the source gate, stays v2, reason recorded; `ROADMAP.md` Phase 12 section: criteria 1 and 2 not marked complete, criterion 3 "SATISFIED by recording the reason", phase checkbox `[ ]`, plan `12-08` listed as the close. All consistent with "Pending by design". The ROADMAP sentence that the 12-CONTEXT file records the PAL reason names a file this verifier does not have (do not infer); the PAL reason itself is in the kept `REQUIREMENTS.md` and `docs/cart-map-sources.md` mentions no PAL row. I did not have the manual: **the PAL source gate is not independently judged** beyond noting that the recorded reason (flag only, no timing constants in the primary source) is the kind of reason the criterion allows.

## A11. Checks run (clone, `/bin/bash`, one at a time; baseline 2026-12-03)

| Check | Result |
|-------|--------|
| core-tests.sh | rc 0, 23 s, `249 cases match checks/core-tests.expected; none skipped` |
| s0-replay.sh | rc 0, 12 s (HiROM guest cases, create-cart-profiles, eight sram cases, controls); `--control` rc 1 with `EXPECTED-FAIL`/`S0-CONTROL ... ok` lines as designed |
| check-ledger.sh | rc 0, `LEDGER clean rows=53`; `--control` rc 1 as designed |
| s0-source, claim-lint, inventory-lint, bash32-compat, check-names, claims-report --check, refusal-twin, s0-profile | rc 0 |
| claims-report --control | rc 1 as designed |
| check-rights --history | rc 0 `RIGHTS clean files=599 blobs=0` (single commit) |
| claim-check.sh | rc 2 without lane results; synthetic-results run above |
| core-mutants (own x2 tables, shipped x2 tables) | see A3 |
| fuzz (own plants, author control) | see A9 |
| Not run (forbidden or out of scope): `scripts/check.sh`, any lane, lane-budget, WASM/WASI, installs, siblings; `fuzz-parsers.sh --target snapshot` and its control, `s0-profile`-adjacent hosted workflows | n/a |

## A12. Part A findings (before the withheld bundle)

| id | sev | finding | evidence | disposition |
|----|-----|---------|----------|-------------|
| F-A1 | W | The work-RAM guard for bank `$7F` (`bank == 0x7Fu`) in `bus_snes_rom_offset` has no test: dropping it survives all 249 cases, both profiles; the ROM would answer `$7F:8000-$FFFF` | mutant `x-h-wram7f` (`c/core/bus.inc:124`); `work/hirom_blind_m` reports `$7F:FFFF` ROM-dependent | add `$7E:8000`/`$7F:8000`/`$7F:FFFF` WRAM-vs-ROM rows to `cart.hirom-peek-table` (a test-only change); source row 6 relies on it |
| F-A2 | W | `$40-$7D:0000-7FFF` coverage is one row: `$7D:0000-7FFF` is untested; shrinking the bound to `$7C` survives all 249 cases | mutant `x-h-7d-low` (`c/core/bus.inc:125`) | add `$7D:0100` and `$FE:0100` low-half rows |
| F-A3 | W | `cart-sram-001` not_tested line 5 says the trace/diff tool cannot see cartridge RAM; the trace records the value of every access to the window | `work/trace_sram.c` output `w1=00ff01ab` vs `00ff0100` | reword: digests and snapshots do not carry the array; the trace shows the cells a guest reads or writes |
| F-A4 | I | `sram.version` below 1 (version 0) is untested: `bytes[4] > 1` survives | mutant `x-s-version` | add a version-0 row to `sram.import-refusals` |
| F-A5 | I | The default fuzz target cannot reach the HiROM validator (a HiROM guard defect is invisible to `fuzz-parsers.sh`); the author control stays valid for the LoROM plant | A9 | accept as documented; if HiROM parsing is ever claimed beyond L0, add a profile argument to the driver |
| F-A6 | I | `claim-lint` is a lexical tripwire: `matching real hardware` passes; `claims-report` drift check catches any change | A7 probe | none for Phase 12 |
| F-A7 | I | `cart-sram-001` sentence on accepted types is imprecise (`$00` only with size 0); RAM size codes 2 and 4 are two-source but not named in this claim | `c/core/sys.c:432-434`, `docs/cart-map-sources.md` row 11c | reword |
| F-A8 | I | Facade NULL bytes is INVALID_ARGUMENT; `docs/checks.md` says a NULL buffer is `sram.length` (true only at core level); pinned by the contract | facade.c:468, F4 mutant | clarify the doc sentence |
| F-A9 | I | `core-tests`/`s0-replay` reuse ledger-pinned images; a spec edit changes nothing until `check-ledger` runs | A5 W2/W4 | by design, note only |
| F-A10 | I | Two equivalent mutant rows re-derived (`size < 52` vs `< 48`; the no-op control); the redundant `sram_allowed` guard in `xkq_core_snes_sram_gate` is equivalent because `sram_size != 0` implies `sram_allowed` | A3 | none |

Part A verdict (before the bundle): the implementation matches both blind derivations with no disagreement; the evidence has two real blind spots (F-A1, F-A2) and one wording overclaim (F-A3). No blocker found in Part A.


---

# PART B (written after Part A was on disk; the withheld bundle was opened only afterwards; Part A is not edited)

## B1. What the withheld material confirms, contradicts, adds

Read: `12-ADVERSARIAL.md` in full; `12-CONTEXT.md` decisions 1 to 16; the `12-08-PLAN.md` must-haves and the `12-07-PLAN.md` lane lines; the `12-05`/`12-04`/`12-02`/`12-03` summaries by search; `12-04-SUMMARY` and the `12-05-SUMMARY` notes; `STATE.md` headline lines. Not read in full: the discuss memos, the other summaries.

**Confirms**
- Every blocker/required correction of the adversarial pass that I could test is realised in the code: separate battery profile (B1, A4 differential), standalone `gen-cart.c` with the G4 files untouched (B2, A4), snapshot guard before the size query (B3; my mutant F2 is killed by the contract), required sweep skipping `cart.`/`sram.` with the 91 unchanged (B4; reproduced: `91 mutant(s) each detected by exactly its declared cases excluded=24`), `snes.mapping-profile-mismatch` only in the HiROM direction (B5), SRAM helper asked before the ROM helper (R3) and double-masked (R4: the SRAM mutants I ran, including the bank and index-mask rows, produced wrong data or case failures, none an out-of-bounds crash), refusal order with recomputed CRC (R5: matches my blind order exactly), zero-fill and reload (R6: `sram-zero-fill` mutant killed), core import gate `clock == 0` (R7), per-machine cart profile (R10).
- The adversarial R8 hand derivation of `0xFC00` and the 48-byte header: my blind file layout and own CRC agree.
- Decision 15 (this verification's mandate) matches what I did, within the one limit stated at the top (no re-fetch of sources).
- The author's own mutant tables disclose their weak rows (`hirom-31-accept` guarded by one case; `sram-zero-fill` relies on fresh pages for one case). My sweeps agree with those disclosures and with the declared sets of the 16 shipped rows (`each detected by exactly its declared cases`).

**Contradicts**
- `12-ADVERSARIAL.md` E4 and `12-05-SUMMARY` ("digests and the trace/diff tool cannot see SRAM") are wrong for the trace; the claim `cart-sram-001` and `docs/checks.md` repeat them. The trace records the value of every bus access in the window (my `trace_sram` run). The pass wrote "say so in `cart-sram-001`" without testing it (F-A3, now confirmed as an inherited, never-tested statement).
- Nothing in the plan or summaries lists the `$7F` WRAM guard or the `$7D` low-half rows as covered; decision 13 promises a HiROM peek table "incl. the WRAM-mirror row", which exists for `$01:0100` and `$7E:8100` only. So F-A1/F-A2 are gaps the plan did not know about, not known-and-accepted limits.

**Adds**
- The PAL stop: `12-CONTEXT.md` decision 9 words the manual's silence as "as read by the Phase 12 discuss lens", and `12-ADVERSARIAL.md` P1 says that pass did NOT re-read the manual; the recorded negative ("the manual gives no PAL line count or clock") rests on one reader. The kept `REQUIREMENTS.md` line 129 and `ROADMAP.md` line 424 state it as fact with the qualifier dropped. This verification could not re-read the manual either (no fetch allowed, the PDF is not in the clone). The stop is the conservative outcome (nothing PAL was built), so the direction is safe, but the sentence is stronger than the evidence (finding F-B1).
- `STATE.md` (withheld copy) headline text says Phase 12 is "next, not started" and its frontmatter says `stopped_at: Completed 12-06-PLAN.md`, while the repository commits say plan 12-07 is complete. The brief says a later commit (`6881093`) keeps STATE current, so this may be an artefact of the withheld snapshot; STATE was out of the clone by design. Not a finding against the phase; listed so the close step re-reads STATE.

## B2. Verdict

**PASS WITH WARNINGS, no blocker.** Phase 12 delivers what its narrowed goal says: HiROM `$21`/`$31` with ExHiROM refused (core and facade only), LoROM battery SRAM with an `xkq-sram-v1` file, a power-cycle guest, wrong-size tests, snapshots of SRAM carts refused, PAL stopped with a recorded reason. The two blind derivations (HiROM table of 930,027 ROM rows and 324,373 not-ROM rows; SRAM file with my own CRC across 40 edits, 8 ordering pairs, 5 sizes) found no disagreement with the code. All 16 shipped mutants and 4 of my 4 facade mutants are detected for the right reasons. The claims stay inside their cited required rows (one false sentence, F-A3). Warnings that should be dispositioned before CRT-01 and CRT-02 flip to complete: F-A1, F-A2 (test blind spots in the HiROM translation, both test-only fixes), F-A3 (claim wording), F-B1 (PAL reason wording). None changes `c/`, `consumer/` or `include/`.

I do not claim: hardware accuracy or compatibility (none is claimed by the phase either); that the recalled HiROM wiring equals the Nintendo manual (not re-fetched); that the lane budget is met (read, not reproduced); anything about Phase 11 equality of the G4 files (single-commit clone).

## B3. Success criteria (ROADMAP Phase 12)

| # | Criterion | Verdict | Evidence |
|--:|-----------|---------|----------|
| 1 | HiROM mapping proven by an original generated fixture with hand-derived expectations, controls and mutants; ExHiROM refused and pinned; no runner, package, snapshot or WASI support | VERIFIED with two coverage warnings | blind table A1 (0 disagreements); guest pass `0x600D`, fail twin `0xDEAD` bits `0x0008` (s0-replay, core-tests green); `cart.hirom-validate-accept` pins `$25`/`$35`; HiROM snapshot UNSUPPORTED/`snapshot.profile`; runner has no HiROM profile; 8 shipped mutants detected exactly; own 12 mutants: 10 detected or argued, 2 survivors (F-A1, F-A2) |
| 2 | LoROM battery SRAM, `xkq-sram-v1`, power-cycle test with an original generated guest, wrong-size tests, snapshots refused | VERIFIED with one test warning and one claim-wording warning | blind SRAM A2 (0 disagreements, refusals leave the machine byte-equal); guest per-cell compare shown with my own files; 8 shipped mutants detected exactly; own 12 mutants: 1 real survivor (version 0, F-A4), 2 equivalents argued; F-A3 |
| 3 | PAL only with a primary source, otherwise the reason recorded and PAL stops | SATISFIED by the recorded stop (conservative); the negative is second-hand | `REQUIREMENTS.md:129`, `ROADMAP.md:424`; no PAL code, id or claim exists (grep of the profile list: `diag-l0,s0-ntsc-lorom,s0-ntsc-hirom,s0-ntsc-lorom-sram`); F-B1 |

## B4. Requirements

| Req | State on disk | Judgement |
|-----|---------------|-----------|
| CRT-01 | `[ ]`, `Pending` (REQUIREMENTS 103, 221) | evidence supports completion with warnings F-A1, F-A2; stays Pending until the phase closes by design |
| CRT-02 | `[ ]`, `Pending` (104, 222) | evidence supports completion with warnings F-A3, F-A4; same |
| REG-01 | v2, STOPPED (129) | consistent with ROADMAP; wording qualifier F-B1 |

## B5. Specific questions of the brief (items 1 to 10)

1. **HiROM translation, blind.** 30 rows (plus the exhaustive sweep) all agree; includes bank bits 6/7, 4 MiB, 128 KiB, 2 MiB, 1 MiB, system area, `$7E/$7F`, `$40-$7D`, `$C0-$FF`, `$80-$BF:8000-FFFF`. No disagreement, including rows the manual is silent on. Limit: recalled, not re-fetched.
2. **SRAM, blind.** Identical to the text: all ids, the order, the gate, size-by-size export identity, snapshot refusal, unchanged machine after every refusal (also after a 300,000-unit advance).
3. **Mutants.** 24 own rows (12 + 12), 4 facade rows, 16 shipped rows. Survivors: `x-h-7d-low`, `x-h-wram7f` (both real), `x-s-version` (real), `x-s-len52-equiv` and `x-s-contentcrc-export` (equivalent, re-derived). Wrong-set kills: the declared sets in my tables were minimal guesses; the larger observed sets are shared-code kills by older cases, not wrong-set kills of the shipped rows (their `each detected by exactly its declared cases` stands).
4. **G4 and LoROM unchanged.** No Phase 12 text in any of the six files or the six ledger rows; LoROM differential 400,000 images, 0 disagreement, wrapper equals `(0,0)`. Cannot diff against Phase 11 (single commit).
5. **Vacuous evidence.** No oracle found that cannot fail; guest sum is not the only SRAM check (verified by behaviour); expected values in the spec are literals; the control cases fail for named reasons (A5). Soft spots: guest cases follow the ledger-pinned image rather than the spec (F-A9); HiROM guest reads 0 and 1 alias under the LoROM formula (documented by the alias audit).
6. **Import gate and snapshot.** No path accepts an import after an advance, with a different cartridge/profile/size, or after a valid-CRC edited header; no snapshot of an SRAM or HiROM machine is taken or restored. SRAM contents are outside `write_state`, the digests and snapshots (the snapshot is refused anyway), but the trace does show the cells a guest reads or writes (F-A3).
7. **Claims.** No scheduled row cited; each `not_tested` line true except the trace sentence; the three-source rows are stated honestly (one- and two-source rows named with their reasons). Imprecise: accepted-types sentence (F-A7).
8. **Lane and ruling.** Required table 91 plus none, `EXPECT_MUTANTS 91`, ceilings 150/240 unchanged in the kept file, required sweep reproduced. The median reading is fair only as the author states it: it is not evidence that the additions were free; the attributed 3.7 s (arithmetic verified) is the estimate; the lane itself was not reproduced.
9. **Fuzz fix.** Anchor correct and unique; control still fails for the right reason (`fuzz.planted-oob`). LoROM guard defect: seen by the default target; HiROM guard defect: NOT seen (F-A5).
10. **Housekeeping.** Consistent; F-B1 for the PAL sentence; STATE not judged (see B1).

## B6. Merged findings (id, severity: B blocker, W warning, I info)

| id | sev | finding | evidence | proposed disposition |
|----|-----|---------|----------|----------------------|
| F-A1 | W | `$7F` work-RAM guard untested; dropping `bank == 0x7Fu` survives all 249 cases (both profiles) | `c/core/bus.inc:124`; mutant `x-h-wram7f` in Part A; blind harness catches it | add `$7E:8000`, `$7F:8000`, `$7F:FFFF` expected-WRAM rows (written WRAM byte differs from the ROM tag) to `cart.hirom-peek-table` and one LoROM row to the pin; test-only |
| F-A2 | W | `$40-$7D:0000-7FFF` has one covering row; `$7D` low half untested (bound `0x7C` survives) | `c/core/bus.inc:125`; mutant `x-h-7d-low` | add `$7D:0100`, `$FE:0100` rows; test-only |
| F-A3 | W | `cart-sram-001` says the trace/diff tool cannot see cartridge RAM; the trace shows values of accessed cells; inherited from adversarial E4, never tested | `claims/cart-sram-001.claim` line `not_tested=SRAM bytes are outside write_state...`; `work/trace_sram.c` | reword the claim, `docs/checks.md` and the xkq.h/sram text if repeated: the array is outside `write_state`, snapshots and digests; the trace shows what the guest reads or writes; regenerate `docs/claims-report.md` |
| F-B1 | W | PAL reason: the manual's silence rests on one reader (`12-CONTEXT` decision 9 "as read by the lens"; `12-ADVERSARIAL` P1 says not re-read); `REQUIREMENTS.md:129`/`ROADMAP.md:424` drop the qualifier; this verification could not re-read the manual | files cited | add "as read by one reviewer; not independently re-read" to the REQUIREMENTS/ROADMAP/decision text, or have the owner or a second reader open the manual pages named; the stop itself is the safe direction |
| F-A4 | I | version 0 refusal untested (`> 1` survives) | mutant `x-s-version`; blind probe shows the real code is right | add a version-0 row to `sram.import-refusals` |
| F-A5 | I | default fuzz target cannot reach the HiROM validator | own HiROM plant: `fuzz-parsers.sh` exit 0 | documented; if HiROM parsing is ever promoted beyond L0 add a HiROM profile to the driver |
| F-A6 | I | `claim-lint` misses "matching real hardware"; `claims-report` drift catches any change | A7 probes | none |
| F-A7 | I | accepted-type sentence in `cart-sram-001` imprecise; RAM size codes 2/4 two-source not named | `c/core/sys.c:432-434`; `docs/cart-map-sources.md` row 11c | reword |
| F-A8 | I | facade NULL bytes is INVALID_ARGUMENT, text says `sram.length` (core-level) | `c/facade/facade.c:468`; F4 | one clarifying sentence in `docs/checks.md` |
| F-A9 | I | `core-tests`/`s0-replay` use ledger-pinned images; spec edit has no effect until `check-ledger` | A5 | by design; note |
| F-A10 | I | equivalent mutants and the redundant `sram_allowed` gate guard re-derived | A3 | none |
| F-B2 | I | `STATE.md` withheld copy reads stale (Phase 12 "not started"; `stopped_at` 12-06) while commits say 12-07 complete | withheld `STATE.md` lines 5-10, 27 | re-read STATE at the close (a later commit may already have fixed it) |

## B7. STOP item list

None. No finding needs a change in `c/`, `consumer/` or `include/`. F-A1, F-A2, F-A4 are `tests/core/` rows; F-A3, F-A7, F-A8 are `claims/` and `docs/`; F-B1 is planning text. If the owner later wants the default fuzz target to cover HiROM, that is `tests/fuzz/` plus `checks/fuzz-parsers.sh` (still not `c/`). Anything beyond that (HiROM SRAM, ExHiROM, runner, WASI, PAL) is outside this phase.

## B8. Recommended actions

1. Add the F-A1/F-A2/F-A4 rows with hand-derived expectations and re-run `core-tests` and `core-mutants --exclude-prefix cart.,sram.`; the new `cart.`/`sram.` rows do not enter the required 91-mutant sweep. Optionally add my three survivors as rows 9 to 11 of the scheduled tables (the tables are at their 8-row cap by the plan's own rule: replace the weakest row or lift the cap with a note).
2. Reword `cart-sram-001` (F-A3, F-A7), run `claims-report.sh` to regenerate, keep the claims at L0 and the evidence list unchanged; add the sentence to `docs/checks.md`.
3. Qualify the PAL sentence (F-B1) or have a second reader check the manual.
4. Then close CRT-01 and CRT-02 with the narrowed, native, model-level wording the 12-08 plan prescribes. Do not widen the claims.

## B9. Probe and command log (full excerpts live in the scratch logs; this is the persisted list)

Scratch tools (all in the verifier scratch directory, none in the repository): `hirom_blind.c` (blind table sweep), `sram_blind.c`, `sram_blind2.c` (own-CRC file set and twin comparisons), `lorom_diff.c` (400,000-image differential with my own oracle), `trace_sram.c` (SRAM visible in the trace), `guest_probe.c` (own SRAM files into the repo's generated guest), `own-hirom.tsv`, `own-sram.tsv` (24 own mutant rows), `fmut.sh` (4 facade mutants), `fz.sh` (own fuzz plants and the author control), `wp.sh` (wrong-expectation probes), `last.sh` (required sweep and the two controls). Key log lines (verbatim):
- `rom rows checked=930027 disagree=0 ; notrom rows checked=324373 rom-dependent=0`
- `compared=400000 disagree=0 wrapper-vs-cart00-disagree=0 accepted lorom=26227 hirom=2191`
- `MUTANT x-h-7d-low survived`, `MUTANT x-h-wram7f survived`, `MUTANT x-s-version survived`, `MUTANT x-s-len52-equiv survived`
- `W1 ... FAIL-REASON: coretest.cart.hirom-peek-table row 2 alias alternative 2 reads the expected byte at +0`; `W3 ... s0.assertions import after the first advance: returned BAD_STATE, expected UNSUPPORTED`
- `LoROM-guard-planted default-fuzz rc=1 ... FAIL-REASON: fuzz.sanitizer-abort target header`; `HiROM-guard-planted default-fuzz rc=0 FUZZ-OK ...`; `author-control rc=1 FAIL-REASON: fuzz.planted-oob`
- `required-sweep rc=0 core-mutants: 91 mutant(s) each detected by exactly its declared cases excluded=24`; both Phase 12 `--control` runs `MUTANT none survived` / `FAIL-REASON: mutants.survived`
- `core-tests: 249 cases match checks/core-tests.expected; none skipped`; `LEDGER clean rows=53`; `claims-report: 17 claim sections match`; `RIGHTS clean files=599 blobs=0`.
The clone's `git status --porcelain` was 0 lines at the end (every mutation ran in a copy). The only file written in the main tree is this one. No commit, no lane, no WASM, no install, no sibling repository, no fetch.
