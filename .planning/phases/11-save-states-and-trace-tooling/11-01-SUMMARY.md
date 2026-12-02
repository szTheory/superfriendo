---
phase: 11-save-states-and-trace-tooling
plan: "01"
subsystem: core
tags: [snapshot, save-state, crc32c, restore, facade, determinism]
requires:
  - phase: 10-05
    provides: required lane baseline B0 (49/49, 102.82 s idle), mutant sweep at 77 of 80, claim and inventory tooling
provides:
  - docs/identifiers.tsv rows save_magic and save_ext active, snapshot_format xkq-save-v1, digest_domain_state xkq-state-v0 (committed alone, before any use)
  - c/core/snap.inc: bitwise CRC-32C, 64-byte header, snapshot writer, xkq_core_sys_read_state (exact inverse of write_state, validate then commit), staged restore
  - xkq_snapshot and xkq_restore in include/xkq/xkq.h and c/facade/facade.c (loops and status mapping only)
  - consumer/state_layout.h: hand-derived 42-section table of the 528408-byte payload, sum-checked and anchored by a case
  - 11 snap.* core cases and the installed contract case snapshot-roundtrip
affects: [11-02, 11-03, 11-04, 11-05, 11-07, 11-08]
tech-stack:
  added: []
  patterns:
    - "snapshot = header + write_state payload + CRC-32C trailer; checks run size, trailer CRC, header, payload validate, commit"
    - "excluded fields reset to xkq_core_sys_init values on every restore; sizeof(xkq_core_sys) pinned by _Static_assert"
key-files:
  created:
    - c/core/snap.inc
    - consumer/state_layout.h
    - tests/core/snap_cases.h
  modified:
    - c/core/sys.c
    - c/core/sys.h
    - c/core/cpu_exec.inc
    - c/facade/facade.c
    - include/xkq/xkq.h
    - tests/core/core_tests.c
    - consumer/tests/contract.c
    - checks/core-tests.expected
    - checks/core-mutants.sh
    - checks/mutants.tsv
    - checks/inventory.tsv
    - checks/s0-replay.sh
    - checks/lane-budget.tsv
    - docs/identifiers.tsv
    - docs/checks.md
    - docs/adr/0001-neutral-identifier-prefix.md
    - .planning/REQUIREMENTS.md
    - .planning/ROADMAP.md
decisions:
  - "Restore refuses pins_emx != 0 and fault != 0; pad0 accepts 0 and 4 only (the sampled I bit); snapshot.trailing is a size above the format size"
  - "The facade tracer is the installed contract case snapshot-roundtrip: the mutant harness links the core object only, so no core case may call xkq_*"
  - "cpu-emx-leak declares seven snap cases (derived from the pins_emx restore rule); mutant count stays 77 of 80"
  - "snap.read-write-identity added: random payload round trip covers fields the three capture guests never exercise"
  - "Lane budget is enforced as a running total of attributed seconds (10 s used of 40 s after this plan)"
metrics:
  completed: 2026-12-02
status: complete
plan_head_before: b1784ec2ea3e23941e1b6ccda34ea7722be6cea8
plan_head_after: 9cf4c8570aba0c899b17133ad3941be744b3bb47
actuals:
  tokens: 27700
  tasks: 3
  commits: 9
---

# Phase 11 Plan 01: S0 snapshot format, restore and tracer Summary

A versioned S0 snapshot (`xkq-save-v1`, 528476 bytes) is written and restored through `xkq_snapshot` and `xkq_restore` with a byte-exact round trip at three capture points; the registry led the code, the excluded fields and the struct size are documented and guarded, and the required lane passes 49/49 in 115.92 s idle.

## What was built

- **Registry first (commit 4a29641, alone):** `save_magic` and `save_ext` flipped to active, `snapshot_format` and `digest_domain_state` added; `check-names` passed on that commit; `snap.inc` first appears in be3b6ea.
- **Core (`c/core/snap.inc`, last include of `sys.c`):** table-free CRC-32C (`xkq_core_crc32c`), `xkq_core_snes_snapshot_write`, `xkq_core_snes_snapshot_restore`, `xkq_core_sys_read_state`. The commit pass assigns every serialized field on its own line in write order and then resets trace ring, `trace_count`, `trace_mark`, `trace_fold`, `trace_overflow`, `sync_policy`, line scratch, `snes_ppu_math_pad`, reserved words and `snes_apu_pad` to their `xkq_core_sys_init` values. CPU range rules are shared with `xkq_core_cpu_read_state` through a new static `cpu_state_ranges_ok` (behaviour of the old function unchanged).
- **Facade:** `xkq_snapshot` (size query, BUFFER_TOO_SMALL, L0 UNSUPPORTED, before load BAD_STATE, faulted machine UNSUPPORTED) and `xkq_restore` (progress seed returned, refusal id, outputs untouched on failure). No memcpy added: `facade-imports.allow` is unchanged. Contract text and `XKQ_S0_SNAPSHOT_BYTES` are in `include/xkq/xkq.h`; the CRC-only sentence is in the header text, `sys.h` and `docs/checks.md`.
- **Layout:** payload 528408 = 131296 (system block and WRAM) + 397112 (S0 extension), re-derived by hand from the macros; header 64, trailer 4. CRC-32C of `123456789` is 0xE3069283 (independent vector) and of 32 zero bytes 0x8A9136AA. `consumer/state_layout.h` has 42 contiguous sections; `snap.layout-sum` checks contiguity, sentinels in the first and last byte of the 8 byte arrays and 57 hand-counted field anchors.
- **Cases (all inventoried):** `snap.crc32c-vector`, `snap.roundtrip-tracer`, `snap.write-read-write`, `snap.read-write-identity`, `snap.restore-used-machine`, `snap.header-canonical`, `snap.size-pin`, `snap.layout-sum`, `snap.capture-midframe`, `snap.capture-dma`, `snap.capture-queued-audible`, plus the installed contract case `snapshot-roundtrip` (row `s0-replay`). Each capture case asserts its property before comparing (frame 1 and line 20..200; `snes_dma_active == 1` with bytes remaining; `snes_input_count == 3` with a non-zero audio ring) and then compares state bytes, framebuffer and audio chunk by chunk over 100 chunks of 4093 clocks (crosses a frame boundary).
- **Probes (not committed):** I planted mutations in a scratch copy and confirmed detection: skipping the VRAM read (caught by `snap.write-read-write` and `snap.capture-midframe`), skipping the `trace_count` reset (`snap.restore-used-machine`), skipping `snes_pending_frame` (only the pending-frame capture inside `snap.write-read-write`), skipping `snes_input_count` (`snap.capture-queued-audible`), `snes_dma_active` (`snap.capture-dma`), and `timer_stage`, `hdma_state`, `noise` (only `snap.read-write-identity`).

## Lane record

| Item | Value |
|------|-------|
| Required lane | PASS 49/49, 49 controls, run 20261202T212158Z-29681, candidate 4d13798 (clean tree) |
| BUDGET line | `BUDGET plan=11-01 real=115.92 load1=4.15 ncpu=18 mode=idle ceiling=150 verdict=ok` |
| Slowest rows | core-mutants 70 s, check-rights 25 s, core-tests 21 s, poison-differential 13 s, checker-selftest 12 s |
| core-tests / core-mutants vs B0 | 21 s vs 20 s (+1), 70 s vs 61 s (+9) |
| Standalone core-mutants | PASS 77, 62 s at load 3.02 |
| Attributed delta, RUNNING TOTAL | +10 s this plan, 10 s of the 40 s phase budget used |

Budget rule written into `docs/checks.md`: the cap-sum warning is resolved as a running total with the per-plan fallback (row becomes scheduled, 11-08 cites only required-lane rows). Each later plan that adds mutants grows `core-mutants` (about +1 s per 10 cases at 77 mutants in the lane), so 11-04 in particular must measure before assuming its cap. The new cases cost about 0.1 to 0.2 s each under the sanitized build.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Facade tracer cannot live in a core case**
- **Found during:** Task 3 standalone mutant sweep (59 mutants not applied)
- **Issue:** the mutant harness copies only `c/`, `tests/` and a few consumer files and links the core object, not the facade; `#include "../../include/xkq/xkq.h"` and `xkq_*` calls broke every mutated test build.
- **Fix:** `snap.roundtrip-tracer` is core level (`xkq_core_snes_snapshot_*`); the facade round trip is the installed contract case `snapshot-roundtrip` (contract.c, `s0-replay.sh` loop and the inventory case-list comment in one commit); `checks/core-mutants.sh` copies `consumer/state_layout.h`.
- **Commit:** ea86655

**2. [Rule 2 - Missing critical] Field-omission guard for fields the capture guests never touch**
- **Found during:** probes (`timer_stage`, `hdma_state` skipped by restore went undetected by the three capture cases)
- **Fix:** case `snap.read-write-identity`: deterministic xorshift payload with only the validated fields patched, read then write must be byte identical.
- **Commit:** fe01508

**3. [Rule 1 - Bug in the plan's premise] The mutant `cpu-emx-leak` fails seven new cases**
- **Issue:** the mutant leaves `pins_emx` non-zero after each instruction; the restore correctly refuses it (11-ADVERSARIAL item 7), so every case that restores an advanced machine fails.
- **Fix:** declared the seven cases in the row's `core=` set with the derivation in `docs/checks.md` (committed alone); the sweep observed exactly that set.
- **Commit:** f59a778

**4. [Minor, plan wording]** a tracer assumption that 136400 clocks lies inside the first frame was wrong (the first frame of the pass guest completes near clock 98801); the case no longer claims it. `xkq_snapshot` on a faulted machine returns UNSUPPORTED without a refusal id (the signature has none); 11-02 documents the final rule. The ADR table rows for the save magic and extension now say active.

## Facts the next plans must know

- **11-02:** `snap_payload_check` (snap.inc) validates only: three enable-word bytes zero, CPU ranges (`cpu_state_ranges_ok`), `fault == 0` (`snapshot.fault`), `pins_emx == 0` and `flat_mode == 0` and `pad0 in {0,4}` and enable byte 1 (`snapshot.field`), reserved zero words (`snapshot.reserved`). The full per-field range table, the preflight differential and the facade-scalar rules (`advanced`, `last_audio_samples`, `last_master_delta`, `snapshot.facade`) are NOT implemented; the header stores the scalars, restore returns them unvalidated. Offsets used by the validator are macros at the top of snap.inc, cross-checked by `snap.layout-sum` through `state_layout.h`. `snap.read-write-identity` fills random bytes and patches only today's validated fields: when 11-02 adds ranges, patch each ranged field in that case or it fails by refusal. Add the contract cases there; `snapshot-roundtrip` already exists, so do not duplicate it. Do not call restore from a runner or consumer before 11-02.
- **11-03:** `xkq_restore` returns progress with ticks, frames, events_applied, audio_samples_total and `time_consumed` = restored `last_master_delta`; the snapshot file is exactly `XKQ_S0_SNAPSHOT_BYTES`; a snapshot at a facade advance boundary only. The first frame of the pass guest completes near clock 98801 (seed 0x0123456789ABCDEF).
- **11-04 (mutants):** every serialized field is assigned on its own uniquely named line of `snap_commit` (`s->field = snap_get32(src, at); at += 4u;`); mutate by value, not by deleting loops. `cpu-emx-leak` already carries seven snap cases. The `snes_pending_frame` omission is visible only to the pending-frame capture in `snap.write-read-write` and to `snap.read-write-identity`; `timer_stage`, `hdma_state` and `noise` omissions only to `snap.read-write-identity`. Mutant count is 77 of 80 (K up to 14 rule unchanged); the sweep takes about 62 s standalone and 70 s in the lane.
- **11-07:** `consumer/state_layout.h` (name, offset, length, flags) is ready; flags 1 marks the eight byte arrays.
- The harness rule: core cases must not include `xkq/xkq.h` or call `xkq_*`.

## Not tested (honest lines)

- Cross-version compatibility (a snapshot from another version is refused, nothing more), WASI round trip (no window requested), rewind and UI, L0 snapshots, battery SRAM, faulted machines, host-owned state.
- The content CRC in the header is accidental-damage protection, not a binding to the cartridge; identity is the runner SHA-256 sidecar (plan 11-03).
- Field ranges beyond the structural set are not validated yet (plan 11-02); the round trip says nothing about hardware, accuracy or compatibility.
- The three capture guests leave SPC700 timers, HDMA and mode 7 at zero; those fields are covered by the random identity case only.

## Known Stubs

None.

## Self-Check: PASSED

- Created files found: `c/core/snap.inc`, `consumer/state_layout.h`, `tests/core/snap_cases.h`.
- Commits found in HEAD: 4a29641, be3b6ea, fe01508, ea86655, f59a778, ba8d51e, 4d13798, c1a7d16, 9cf4c85 (registry commit 4a29641 is an ancestor of be3b6ea).
- Checks: `grep -c '^snapshot_format' docs/identifiers.tsv` is 1, `^save_magic.*active` is 1, `facade-imports.allow` unchanged since 084a9c4, `snap.inc` has no `seed`, 11 `snap.*` cases listed, lane PASS 49/49.
