---
phase: 03-s0-vertical-slice
plan: "08"
subsystem: emulator-core
tags: [c17, snes, nmi, irq, vblank, loROM, original-diagnostic]
requires:
  - phase: 03-07
    provides: candidate S0 beam/frame timeline and canonical interrupt-entry seam
provides:
  - mapped per-instance NMI, V-Blank and IRQ status/enable behavior with read acknowledgement and pure peek
  - original generated LoROM guest that enters NMI and IRQ vectors and records counts/order in WRAM
  - scheduler ADR links from real event cases to the implemented sync points
affects: [03-09, 03-10, 03-11, 03-14]
actuals:
  tokens: 18605
  tasks: 2
  commits: 4
commits: 4
plan_head_before: 4b08b36ce6cd50505cef41bcc871c4f17df8f9db
plan_head_after: 9651eb4e4642d624e923152c8a00c0942cf71929
tech-stack:
  added: []
  patterns:
    - derive SNES interrupt lines from canonical beam time at device access and CPU poll boundaries
    - keep mapped status read effects separate from pure device peek
    - assert event order through guest vectors and a guest-owned WRAM report
key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-08-task1-red-interrupt-events.json
    - .planning/phases/03-s0-vertical-slice/03-08-task1-red-interrupt-ties.json
    - .planning/phases/03-s0-vertical-slice/03-08-task1-red-status-peek.json
    - .planning/phases/03-s0-vertical-slice/03-08-task2-red-guest.json
  modified:
    - c/core/bus.inc
    - c/core/sched.inc
    - c/core/sys.c
    - c/core/sys.h
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/mutants.tsv
    - tools/gen-s0.c
    - fixtures/s0/diag-s0.spec
    - fixtures/LEDGER.tsv
    - checks/s0-replay.sh
    - consumer/tests/contract.c
    - docs/adr/0003-scheduler-and-stall-seam.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md
key-decisions:
  - "Use line 224 for V-Blank and HTIME*4 for the horizontal compare in this deterministic candidate model; these are model assumptions, not hardware-qualified timing facts."
  - "At a same-time NMI/IRQ tie, settle and enter NMI first, then IRQ, as asserted by the original guest's handler sequence."
  - "A late enable does not synthesize an edge, whether the status flag remains pending/unread or was already acknowledged; repeated enable writes preserve that result."
  - "Keep MAC-02 open until basic DMA is implemented; keep G4 open and make no hardware-accuracy claim."
patterns-established:
  - "Read status value before applying its acknowledgement side effect; peek returns the same observation without acknowledgement or latch changes."
  - "Check generated guest event behavior through real CPU vectors and guest WRAM, while treating progress/video/audio digests as repeatability observations only."
requirements-completed: [MAC-06, PRF-01]
coverage:
  - id: D1
    description: "Mapped V-Blank/NMI/IRQ state follows the tested access, acknowledgement and tie-order model while pure peek and separate bus latches remain intact."
    verification:
      - kind: unit
        ref: "checks/core-tests.sh — 123 cases, including s0.interrupt-events, s0.interrupt-ties and s0.status-peek"
        status: pass
    human_judgment: false
  - id: D2
    description: "The original guest enters NMI and IRQ vectors and its installed replay report asserts one of each in NMI-first order."
    requirement: MAC-06
    verification:
      - kind: integration
        ref: "checks/s0-source.sh and checks/s0-replay.sh — guest PASS/FAIL report, event counts/order, corrupted-order control"
        status: pass
      - kind: unit
        ref: "checks/core-mutants.sh — 14 exact mutants; none control retains its documented survival failure"
        status: pass
    human_judgment: false
duration: 65m
started: "2026-11-11T05:14:39-05:00"
completed_at: "2026-11-11T06:20:00-05:00"
completed: "2026-11-11"
status: complete
---

# Phase 3 Plan 08: Guest V-Blank, NMI and IRQ integration Summary

**Mapped NMI/V-Blank/IRQ behavior now reaches real guest vectors, and the original LoROM diagnostic reports interrupt counts and NMI-first order through guest-owned WRAM.**

## Performance

- **Duration:** approximately 65 minutes, measured from the first recorded plan commit through summary creation.
- **Started:** 2026-11-11 05:14:39 EST (first task RED commit; preparatory inspection preceded it).
- **Completed:** 2026-11-11 06:20:00 EST.
- **Tasks:** 2/2.
- **Files changed by task commits:** 18.

## Accomplishments

- Mapped candidate SNES `$4200`, `$4207`–`$420A`, and `$4210`–`$4212` behavior in per-instance core state. Register accesses settle events at the modeled effect time and continue through the existing bus accounting and CPU interrupt-entry path.
- Kept status reads and pure peeks distinct: reads return the observed status before acknowledging it; peeks do not acknowledge or change time/latches. Tests preserve partial driven masks and separate CPU, CPUINT, PPU1 and PPU2 latch ownership.
- Added source-built NMI and IRQ handlers at real vectors. The guest reads and acknowledges status, increments WRAM counters, and records the expected NMI-first sequence. Its report fails visibly if either event is missing or the event count/order differs.
- Extended the installed runner's semantic assertions and corrupted-order control, refreshed the exact generated fixture ledger, and linked scheduler ADR sync points to the tested cases.
- Preserved the arithmetic PASS/FAIL guest paths, frame continuation behavior and separate progress/video/audio observations.

## Task Commits

1. **Task 1 RED:** `152bff4` — failing runtime interrupt, tie and status-peek assertions.
2. **Task 1 GREEN:** `db1b6b2` — mapped NMI, V-Blank and IRQ events.
3. **Task 2 RED:** `10a6cae` — captured missing guest event report and strengthened repeated-enable coverage.
4. **Task 2 GREEN:** `9651eb4` — made the original guest prove interrupt order.

The final plan metadata commit records this summary and planning-state updates separately.

## RED / GREEN Evidence

- Task 1 RED was behavioral: before implementation, runtime core cases observed missing V-Blank/NMI/IRQ behavior, incorrect acknowledgement observations and missing real guest interrupt counts. The three records are `03-08-task1-red-interrupt-events.json`, `03-08-task1-red-interrupt-ties.json` and `03-08-task1-red-status-peek.json`. The same cases passed after the core mapping and scheduler settlement changes.
- Task 2 RED used the original generated guest and semantic expectations for one NMI, one IRQ and sequence value 2. The pre-change guest returned arithmetic PASS with all three interrupt report fields at zero. `03-08-task2-red-guest.json` records those actual assertion failures; this was a guest behavior failure, not a registration or compilation failure.
- A supplemental temporary build-output control disabled the guest's `$4200` interrupt enable without changing tracked source. The installed runner then observed `dead`, failure bit 1, zero event flags/counts/order, and all six missing-interrupt assertions passed. The log is `build/check/work/03-08-task2-no-interrupt-control.log`.

## Verification

- With `CMAKE_BUILD_PARALLEL_LEVEL=4`, `/bin/bash checks/core-tests.sh`, `/bin/bash checks/cpu-vectors.sh --set sample`, `/bin/bash checks/core-purity.sh`, `/bin/bash checks/wasm-core-object.sh`, `/bin/bash checks/s0-source.sh`, `/bin/bash checks/check-ledger.sh`, `/bin/bash checks/s0-replay.sh` and `/bin/bash checks/scheduler-adr.sh` all passed. Combined evidence is in `build/check/work/03-08-final-verification.log`.
- The core inventory matched and ran all **123 cases with none skipped**. The three interrupt cases passed. The sample CPU vector set passed **3,060 vectors**; core purity and the import-free wasm32 object checks passed.
- The source/ledger checks reproduced all five generated outputs, independently checked vectors and checksum, and reported `LEDGER clean rows=19`.
- Headless replay used seed `0123456789abcdef`, the candidate `s0-ntsc-lorom` profile and requested end 90,000. The PASS guest reported `600d`, failure bits `0000`, NMI=1, IRQ=1 and event order 2; the FAIL guest reported `dead` and failure bit 1 without success digests. The installed replay passed its 13 controls, including the corrupted-event-order assertion, and retained the L0 smoke. Digests remain repeatability observations, not correctness evidence. The replay portion took 5 seconds.
- `/bin/bash checks/core-mutants.sh` detected all **14 mutants using exactly their declared case sets** (`build/check/work/03-08-final-mutants.log`). Following the fresh positive baseline, assertion-by-assertion comparison showed only `bus-double-charge` gained true failures: `s0.guest-pass`, `s0.guest-fail` and `s0.view-state`, because the extra bus charge moves guest completion past the line-224 report deadline. All other mutant sets matched their prior exact expectations.
- The unchanged none control was checked against its documented contract: all core cases passed, then it reported `MUTANT none survived` and `FAIL-REASON: mutants.survived`. The control itself and its expected token were not changed to fit a wrapper.
- Negative controls passed: core inventory drift failed on the planted extra case, source-byte drift was rejected, the corrupted replay expectation failed as `s0.assertions`, and the no-interrupt guest control failed its expected PASS while satisfying all missing-event assertions. Logs are under `build/check/work/03-08-*control.log`.

## Timing Model and Limits

These choices make the candidate model deterministic and falsifiable. They are not asserted as hardware truth:

- V-Blank begins at line 224; horizontal compare uses `HTIME*4` master clocks.
- At a same-time NMI/IRQ tie, scheduler settlement makes the guest observe NMI first and IRQ second.
- A status read samples the current flag then acknowledges it. A peek is side-effect free.
- Enabling late does not synthesize an edge in either distinct state: a flag still pending/unread, or a flag already acknowledged by the tied status read. Repeated enable writes do not create duplicate edges.
- The tests cover access before, at and after modeled event boundaries and acknowledgement cases. Register masks and unsupported behavior remain the declared candidate implementation.

MAC-02 remains pending because it also requires basic DMA, which is planned separately. G4 remains open; this automation does not qualify a hardware profile or establish SNES timing accuracy.

## Files Created or Modified

- `c/core/sys.h`, `c/core/sys.c`, `c/core/bus.inc`, `c/core/sched.inc` — per-instance status/timer state, mapped behavior, and event settlement before CPU sampling.
- `tests/core/core_tests.c`, `checks/core-tests.expected` — behavioral interrupt, tie, acknowledgement, late-enable, peek and guest assertions.
- `tools/gen-s0.c`, `fixtures/s0/diag-s0.spec`, `fixtures/LEDGER.tsv` — original guest vectors/report semantics and exact generated identities.
- `checks/s0-replay.sh`, `consumer/tests/contract.c` — public event assertions and sufficient completion budget for the real guest path.
- `checks/mutants.tsv` — only the assertion-attributed bus-double-charge failures added.
- `docs/adr/0003-scheduler-and-stall-seam.md` — case-linked sync points and explicit model limits.
- `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` — measured 03-08 task validation statuses.
- The four `03-08-task*-red-*.json` records — pre-implementation semantic failures.

## Decisions Made

- Keep the shared CPU entry path as the sole route into NMI and IRQ vectors; no facade injection or debug endpoint was added.
- Keep read acknowledgement, peek observation and the separate bus latches explicit in the device boundary.
- Treat line 224, `HTIME*4`, NMI-first tie ordering and no synthetic late-enable edge as named model assumptions awaiting hardware qualification.
- Keep MAC-02 pending until DMA lands, and keep G4 open.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Incorrect test horizon] Extended core guest assertions to the first V-Blank report window.**
- **Found during:** Task 2 (guest event report and mutant attribution).
- **Issue:** Existing core guest cases stopped at 10,000 clocks, before the new line-224 interrupt/report path, so a first expanded mutant run produced common-mode failures across the matrix. These were harness/oracle horizon failures, not mutant kills.
- **Fix:** Ran the new guest tests against the fresh unmutated core, moved their completion target to 48,000 clocks, and confirmed the candidate line remained 224. Then ran the unmutated none control before changing any expected mutant sets.
- **Files modified:** `tests/core/core_tests.c`, `checks/mutants.tsv`.
- **Verification:** Fresh core suite passed 123/123; the none control showed the documented survival output. A full matrix comparison against prior expected sets attributed only three new failures to `bus-double-charge` (`s0.guest-pass`, `s0.guest-fail`, `s0.view-state`).
- **Committed in:** `9651eb4` (test horizon) and `9651eb4` (exact expected set; same task commit).

**2. [Rule 3 - Required dependency horizon] Increased installed contract completion budget for the real interrupt guest.**
- **Found during:** Task 2.
- **Issue:** The installed contract's prior 10,000-clock advance ended before V-Blank and the guest-owned event report.
- **Fix:** Advanced those contract cases through 50,000 clocks and asserted the event report explicitly; kept core beam-state assertions at 48,000 so they still observe line 224.
- **Files modified:** `consumer/tests/contract.c`, `checks/s0-replay.sh`, `tests/core/core_tests.c`.
- **Verification:** Installed replay and full integration chain passed, including the generated PASS and FAIL guests.
- **Committed in:** `9651eb4`.

**Baseline-first lesson:** After fixture, program semantics or runtime changes, first pass the fresh unmutated suite and the unchanged `none` control against the new fixture. Common-mode harness/oracle failures are not mutant kills. Update only exact sets supported by failing assertion text after that baseline; preserve the documented none-control exit/token contract.

**Total deviations:** 2 auto-fixed.
**Impact on plan:** The narrow contract and test-budget changes were required to observe the real event path. They preserve the existing core/flat/seed/frame behavior and the exact 14-mutant cap.

## Issues Encountered

- The first expanded mutant run failed all cases because the core guest fixture deadline still stopped before line 224. After the 48k target was independently confirmed against the fresh positive core suite, only the attributed bus-double-charge assertions were added. This diagnosis and rule are recorded in `checks/mutants.tsv` and above.
- A wrapper initially treated the expected none-control output as a generic failure. It was corrected to recognize the documented `MUTANT none survived` contract; the control's expected output was unchanged.

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

- Interrupt/status behavior is available for subsequent timeline, DMA, input and replay plans through the canonical core boundary.
- MAC-02 remains open until basic DMA is implemented; G4 remains an owner decision before any profile-scoped claim.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*

## Self-Check: PASSED

- Summary file exists at the required plan path.
- All four task commits are ancestors of the current branch.
- No added stub, TODO or FIXME pattern was found in the task diff; `git diff --check` passed.
