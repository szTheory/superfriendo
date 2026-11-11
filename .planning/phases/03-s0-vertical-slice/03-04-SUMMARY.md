---
phase: 03-s0-vertical-slice
plan: "04"
subsystem: machine-core
tags: [C17, SNES, LoROM, deterministic-core, generated-diagnostic]

requires:
  - phase: 02
    provides: canonical 65C816 CPU, shared bus accounting, seeded power-on and serialization contract
  - phase: 03-03
    provides: source-owned generated PASS/FAIL LoROM diagnostic images
provides:
  - opt-in SNES envelope with immutable borrowed LoROM view
  - bounds-first LoROM loader validation and ROM/WRAM mapping in the canonical CPU and bus
  - guest-visible PASS/FAIL execution and instance-isolation evidence
affects: [03-05, 03-06, machine-core, loader, state-serialization]

actuals:
  tokens: 11098
  tasks: 2
  commits: 8
commits: 8
plan_head_before: 360189bbd6b9e233ea4804483a6c1b9fe3c1dfa4
plan_head_after: 5b4512fefefe80b3f329ee11851fa3a11f5cd522

tech-stack:
  added: []
  patterns: [validated-envelope-tail-view, shared-cpu-bus-cartridge-execution, strict-refusal-before-mutation]

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-04-task1-red-evidence.json
    - .planning/phases/03-s0-vertical-slice/03-04-task2-red-evidence.json
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/bus.inc
    - c/core/sched.inc
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - docs/adr/0002-bus-contract.md
    - docs/adr/0003-scheduler-and-stall-seam.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md
    - .planning/WINDOWS.md

key-decisions:
  - "Keep immutable ROM bytes and length in a caller-owned envelope tail, outside the legacy mutable state and its serialized prefix."
  - "Execute the source-generated PASS/FAIL programs with the existing CPU and bus; unsupported device windows remain open bus in this ROM-only tracer."
  - "Map the supported full-bank LoROM ranges alongside upper-window aliases and WRAM, with ROM writes ignored."

patterns-established:
  - "A validated SNES-mode flag is the only path that permits bus access to the documented immutable ROM-view tail."
  - "ROM loader refusal and state ownership cases are named, inventoried host-harness tests with exact expected outcomes."

requirements-completed: [MAC-01, MAC-06, COR-02]
coverage:
  - id: D1
    description: "The original generated PASS and deliberate FAIL guests execute through the canonical CPU and bus and report distinct verdicts in WRAM."
    requirement: MAC-01
    verification:
      - kind: integration
        ref: "/bin/bash checks/s0-source.sh; /bin/bash checks/core-tests.sh; core cases s0.guest-pass and s0.guest-fail"
        status: pass
    human_judgment: false
  - id: D2
    description: "Malformed images are rejected before state mutation, and supported ROM, bank aliases, boundaries, ROM immutability and WRAM mappings are checked."
    requirement: MAC-06
    verification:
      - kind: unit
        ref: "tests/core/core_tests.c cases s0.loader-refusals and s0.rom-boundaries; /bin/bash checks/core-tests.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: "Serialized SNES state excludes ROM ownership data, preserves the legacy prefix and runs two guest instances independently in one process."
    requirement: COR-02
    verification:
      - kind: unit
        ref: "tests/core/core_tests.c case s0.view-state; /bin/bash checks/power-on-golden.sh"
        status: pass
    human_judgment: false

duration: 55min
completed: 2026-11-11
status: complete
---

# Phase 3 Plan 4: LoROM Guest on the Canonical Core Summary

**The shared 65C816 core now validates, maps, and executes the original LoROM PASS/FAIL guests through caller-owned SNES envelopes.**

## Performance

- **Duration:** 55 min
- **Started:** 2026-11-11T05:41:48Z
- **Completed:** 2026-11-11T06:36:27Z
- **Tasks:** 2
- **Files modified:** 12, including the broken-windows entry for the intentional event seam

## Accomplishments

- Added an opt-in `xkq_core_snes` envelope whose state is first and whose immutable ROM view follows at the asserted state boundary. Validated SNES power-on checks the complete image before changing machine state; bare `sys` and flat-tail callers retain their existing contracts.
- Added strict LoROM refusal checks for null, size bounds and power-of-two shape, copier prefix, header ambiguity, supported mapping/cartridge/SRAM/region policy, reset vector, checksum pair and declared size. Reads use the existing bus timing, latch and trace accounting. ROM writes do not change the borrowed image.
- Mapped LoROM upper-window aliases and the full `$40-$7D` / `$C0-$FF` banks, plus existing WRAM mirrors. The boundary test found and closed missing `$40:0000` and `$C0:0000` full-bank cases.
- Ran real generated guest instructions to WRAM. At observation target 10,000 master clocks, PASS reported `verdict=600d`, `failure_bits=0000`, clock 10,010 and 1,352 accesses; FAIL reported `verdict=dead`, `failure_bits=0001`, clock 10,006 and 1,351 accesses.
- Confirmed SNES extension serialization is bounded and excludes ROM pointers/content, legacy serialized bytes remain intact, and separate PASS/FAIL envelopes remain isolated when interleaved in one process.
- Both task verification chains passed; the core harness ran all 115 inventoried cases with none skipped. Power-on goldens passed all 39 rows. ADR checks, Mach-O/ELF purity checks and the import-free wasm32 MVP object also passed.

## Task Commits

1. **Task 1 RED: Assert LoROM reset-vector access** - `04d3334` (test)
2. **Task 1 GREEN: Execute generated LoROM guests in core** - `06bab53` (feat)
3. **Task 2 RED: Cover LoROM boundaries and loader ownership** - `0d581e6` (test)
4. **Task 2 GREEN: Map full LoROM bank windows** - `1fd8a5c` (feat)
5. **Task 2: Assert reset-vector and WRAM boundaries** - `e36b236` (test)
6. **Task 2: Document LoROM core seams** - `c097da7` (docs)
7. **Task 2: Run isolated LoROM guests together** - `310120e` (test)
8. **Record TDD and validation evidence** - `5b4512f` (docs)

**Plan metadata:** To be committed with execution bookkeeping.

## Files Created/Modified

- `c/core/sys.h`, `c/core/sys.c` - SNES envelope/view contract, strict validator, power-on binding, static device/event seams and SNES-only serialized extension.
- `c/core/bus.inc`, `c/core/sched.inc` - shared full-bank ROM reads, WRAM behavior and SNES event-settlement dispatch.
- `tests/core/core_tests.c`, `checks/core-tests.expected` - guest, refusal, mapping, serialization and two-instance cases.
- `docs/adr/0002-bus-contract.md`, `docs/adr/0003-scheduler-and-stall-seam.md` - explicit SNES integration rules without changing historical Phase 2 open-bus evidence.
- `.planning/phases/03-s0-vertical-slice/03-04-task1-red-evidence.json`, `.planning/phases/03-s0-vertical-slice/03-04-task2-red-evidence.json` - machine-classified TDD red evidence.
- `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` - measured pass status for plan rows 03-04.1 and 03-04.2.
- `.planning/WINDOWS.md` - tracks the intentional no-event behavior until device slices own scheduled events.

## Decisions Made

- Keep ROM bytes borrowed and immutable in the envelope tail, never in serialized mutable state; require SNES mode before the shared bus reads that tail.
- Preserve the legacy state prefix and flat-tail placement. Two instance tests prove that each envelope reads its own cartridge and keeps its own WRAM report.
- Keep unsupported device windows open bus in this ROM-only tracer. This is not evidence of PPU, DMA, input, audio or hardware timing accuracy.

## Test Evidence

Task 1 passed the complete tracer chain (all commands run with the four-job cap):

```text
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/s0-source.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/core-tests.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/cpu-vectors.sh --set sample
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/cpu-vectors.sh --set mini
/bin/bash checks/core-purity.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/wasm-core-object.sh
```

Task 2 passed:

```text
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/core-tests.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/power-on-golden.sh
/bin/bash checks/scheduler-adr.sh
/bin/bash checks/core-purity.sh
CMAKE_BUILD_PARALLEL_LEVEL=4 /bin/bash checks/wasm-core-object.sh
```

- `s0.guest-pass`, `s0.guest-fail`, loader refusal, boundary and state-ownership cases are inventoried in `checks/core-tests.expected`; the generated image source and identity remain in `fixtures/s0/diag-s0.spec` and the Phase 3 fixture ledger. Generated images remain build-only outputs.
- RED for `s0.guest-fail` is saved in `03-04-task1-red-evidence.json`; replaying commit `04d3334` showed the unbound LoROM reset vector read as open bus `$0000`. RED for `s0.rom-boundaries` is saved in `03-04-task2-red-evidence.json`; `$40:0000` returned undriven data before the full-bank map was added. Both records classify as `RED_EVIDENCE_OK`.
- Validation rows `03-04.1` and `03-04.2` record `pass`. No G4 decision or hardware-accuracy claim is inferred from these automated checks.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 3 - Blocking] Keep the SNES extension compatible with core purity and flat-tail code generation**

- **Found during:** Task 1 purity verification
- **Issue:** The first field placement and API parameter name triggered the existing purity scanner/source contract and produced a vector bit-copy in the ELF object.
- **Fix:** Placed the SNES mode fields after the existing pad words and named the power-on argument `power_value`; this keeps the original prefix/alignment contract and avoids the forbidden code generation.
- **Files modified:** `c/core/sys.h`, `c/core/sys.c`
- **Verification:** `checks/core-purity.sh` and the complete Task 1 verification chain passed.
- **Committed in:** `06bab53`

**Total deviations:** 1 auto-fixed (Rule 3 - Blocking). The change was required to preserve the existing purity and allocation contracts; no scope was added.

## Issues Encountered

- The first boundary run showed full-bank lower windows `$40-$7D` and `$C0-$FF` were not mapped. The RED record isolated `$40:0000`; the implementation and boundary coverage now include those banks and aliases.
- A checked peek of an unsupported row represents open bus through its undriven mask and latch source; it does not use the NOMEM bit. The test asserts the byte, mask and source that define that contract.

## Known Stubs

- `c/core/sys.c:229` — SNES event settlement is a no-op until a device slice owns scheduled events; the ROM-only tracer schedules none. This is tracked as open entry 3 in `.planning/WINDOWS.md` and does not prevent the guest execution goal.

## User Setup Required

None - no external service, dependency or toolchain configuration is required.

## Next Phase Readiness

- The core-side guest path is ready for plan 03-05 to exercise through the installed headless consumer. No user action is needed.
- G4 remains open. This ROM-only tracer does not establish a confirmed hardware profile or hardware accuracy; remaining device and timing work stays in its planned slices.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*

## Self-Check: PASSED

- Summary exists at the expected phase path.
- All eight task/evidence commits listed above are ancestors of `5b4512f`.
- The plan ledger measures 8 commits from `360189bbd6b9e233ea4804483a6c1b9fe3c1dfa4` through `5b4512fefefe80b3f329ee11851fa3a11f5cd522`.
