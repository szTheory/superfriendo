---
phase: 03-s0-vertical-slice
plan: "11"
subsystem: input
tags: [snes, standard-pad, timed-input, C4, guest-report, c17]

requires:
  - phase: 03-10
    provides: [shared-bus DMA, candidate frame delivery, original S0 guest and installed replay]
provides:
  - Per-instance bounded timestamp queue for one standard pad on physical port 1
  - Independent manual serial and automatic pad captures with guest-visible canonical values
  - Public S0 facade delivery and replay coverage for capture edges, lookahead and instruction overshoot
affects: [03-12-audio, 03-13-state-isolation, C4, standard-pad]

actuals:
  tokens: 17518
  tasks: 2
  commits: 5
plan_head_before: 0a6304b8e369c43a65ff362029d46c576a59baed
plan_head_after: bd7d3f333e98aac0424f058108bd92159a743d75

tech-stack:
  added: []
  patterns:
    - Timestamped input is per-instance canonical machine state; the facade only validates and queues it.
    - Manual serial and auto-poll captures use separate state and share explicit timestamp tie ordering.
    - The installed guest and independent core tests assert captured values instead of treating accepted events as applied events.

key-files:
  created:
    - .planning/phases/03-s0-vertical-slice/03-11-task1-red-manual.json
    - .planning/phases/03-s0-vertical-slice/03-11-task1-red-auto.json
    - .planning/phases/03-s0-vertical-slice/03-11-task2-red-installed.json
  modified:
    - c/core/sys.h
    - c/core/sys.c
    - c/core/sched.inc
    - c/facade/facade.c
    - include/xkq/xkq.h
    - tests/core/core_tests.c
    - checks/core-tests.expected
    - checks/s0-replay.sh
    - checks/mutants.tsv
    - tools/gen-s0.c
    - fixtures/s0/diag-s0.spec
    - fixtures/LEDGER.tsv
    - docs/decisions/phase3-timing.md
    - docs/adr/0003-scheduler-and-stall-seam.md
    - .planning/phases/03-s0-vertical-slice/03-VALIDATION.md

key-decisions:
  - "Keep host buttons in B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R bit order; translate explicitly to the Nintendo manual's reversed CPU register bit order."
  - "Treat SD12-SD15 as four reserved zero bits within the 16-bit auto report; SD16 connected status is separate, and later manual reads idling high remain a candidate-model choice."
  - "Withdraw the old provisional 256-master-clock multiple constraint because it contradicts the selected one-per-field recurrence and lacks a cited source; retain the recurrence as an unqualified candidate."

patterns-established:
  - "Input events apply at absolute master-clock timestamps in insertion order before captures at an equal timestamp; events_applied counts consumed events, not enqueues."
  - "Check the canonical host mask, hardware register encoding, guest report, and timing boundary with separate expectations."

requirements-completed: [MAC-03, MAC-06, COR-03, PRF-01]

coverage:
  - id: D1
    description: "Port-1 input is captured through independent manual serial and auto-poll paths, including queue refusal, boundary ties and pending-state isolation."
    requirement: MAC-03
    verification:
      - kind: unit
        ref: "/bin/bash checks/core-tests.sh; 133 cases, no skips; /tmp/superfriendo-03-11-final-core-tests.log"
        status: pass
      - kind: unit
        ref: "/bin/bash checks/core-purity.sh && /bin/bash checks/wasm-core-object.sh (Task 1 verification)"
        status: pass
    human_judgment: false
  - id: D2
    description: "The moved-prefix installed runner delivers timestamped input into guest-visible manual and auto captures and rejects absent, wrong and shifted inputs."
    requirement: COR-03
    verification:
      - kind: integration
        ref: "/bin/bash checks/s0-replay.sh; /tmp/superfriendo-03-11-s0-replay.log"
        status: pass
      - kind: integration
        ref: "/bin/bash checks/s0-source.sh && /bin/bash checks/check-ledger.sh && /bin/bash checks/l0-controls.sh && /bin/bash checks/facade-imports.sh"
        status: pass
    human_judgment: false
  - id: D3
    description: "The timing record separates Nintendo manual bit-layout facts from the candidate queue, capture-edge and recurrence choices."
    requirement: PRF-01
    verification:
      - kind: other
        ref: "docs/decisions/phase3-timing.md#C4 input timestamps and ordering; checks/scheduler-adr.sh"
        status: pass
    human_judgment: true
    rationale: "Automated replay establishes deterministic candidate behavior but cannot qualify physical SNES timing or resolve the later G4 profile decision."

duration: 90min
completed: 2026-11-11
status: complete
---

# Phase 03 Plan 11: Timed Port-1 Joypad Capture and C4 Summary

**Timestamped S0 input now reaches independent manual and auto-poll captures, and the original guest reports both canonical pad values through the installed replay path.**

## Performance

- **Duration:** 90 minutes from the first retained RED commit.
- **Started:** 2026-11-11T10:08:21-05:00
- **Completed:** 2026-11-11T11:38:49-05:00
- **Tasks:** 2
- **Files modified:** 19, including source, checks, documentation and RED evidence.

## Accomplishments

- Added a bounded 16-event, per-instance port-0/physical-port-1 queue with validation for supported button bits, timestamps, ordering and capacity. S0 `xkq_set_input` now maps to that canonical queue without changing the L0 path or allocating during advance. `events_applied` advances only when the scheduler consumes an event.
- Implemented `$4016` strobe/latch/serial reads and `$4200`, `$4212`, `$4218/$4219` automatic polling. Manual and automatic state are independent. The 288-byte input serialization extension begins at `XKQ_SYS_STATE_BYTES + 60`, leaving the older prefix intact; pending queue isolation, array offsets and the extension-relative PPU offsets are checked by roundtrip/state tests.
- Extended the original diagnostic report with independent manual and auto values. The asymmetric host mask `0x0A52` (Y, Up, Left, X, R) must be reported by both paths; its hardware encoding is `$4219=0x4A`, `$4218=0x50`.
- Added moved-prefix replay controls around auto-start `S=VBlank+384` and busy-end `E=VBlank+4608`, plus absent/wrong input, lookahead and instruction-overshoot cases. Replay verifies guest values and applied-event counts separately from machine progress, raw video and silent audio observations.
- Kept the earlier provisional ADR constraint reconciliation explicit: `1364*262=357368=1395*256+248`, so one event per field cannot also recur on a 256-clock multiple. The old constraint has no cited Nintendo basis and is withdrawn; the one-per-field rule remains a model candidate, not a hardware fact. G4 and all hardware-accuracy claims remain open.

## Red/Green Evidence

- Task 1's manual RED is retained in `03-11-task1-red-manual.json`: the rebuilt mapped-bus test expected `$4016` to drive B=0, but observed byte `0x01` with driven mask `0x00` because serial data was not implemented. The auto RED independently expected `$4212` busy bit 0 driven and observed byte `0x81` with driven mask `0x80`.
- Task 2's installed RED is retained in `03-11-task2-red-installed.json`: the moved-prefix replay reached public `xkq_set_input` and exited with `FAIL-REASON: facade.UNSUPPORTED set_input` before guest assertions.
- The final core baseline passes all 133 inventoried cases with no skips. A first run exposed two older guest helpers that relied on implicit neutral input. They now queue the fixture's explicit `0x0A52` state at timestamp 0 before guest execution.

## Verification Evidence

- Task 1 verification passed: `/bin/bash checks/core-tests.sh`, `/bin/bash checks/core-purity.sh`, and `/bin/bash checks/wasm-core-object.sh`. The final fresh core baseline after all guest-helper fixes is recorded at `/tmp/superfriendo-03-11-final-core-tests.log` and reports `133 cases match checks/core-tests.expected; none skipped`.
- The final moved-prefix replay passed. At S−1 (`47352`) and S (`47353`), the guest records manual and auto `0x0A52` and one applied event; S+1 misses the automatic capture and the guest fails. An absent event reports `events=0`; the wrong-state control reports the actual wrong mask. A timestamp `1365` reached after a first requested target of `1364` passes lookahead; a separate `1365` event is applied after an exclusive requested end of `1366` only when returned progress proves the instruction overshoot. The log is `/tmp/superfriendo-03-11-s0-replay.log` (10 seconds).
- Source regeneration passed for five byte-identical generated outputs; the ledger reports 19 clean rows. L0 controls (six variants), facade import checks and scheduler ADR validation passed. The final replay separately reported PASS/FAIL guest states, copied pixels and independent progress/video/audio digests.
- The final fresh mutation run passed all 14 exact declared mutant sets at `/tmp/superfriendo-03-11-final-core-mutants.log`. One expectation changed after fixing the guest precondition: `bus-double-charge` now detects `s0.view-state` rather than `s0.guest-pass`; the other 13 sets matched. The `--control` run printed the required `MUTANT none survived` and `FAIL-REASON: mutants.survived` sentinel at `/tmp/superfriendo-03-11-final-none.log`.
- The public source facts and candidate assumptions are distinguished in `docs/decisions/phase3-timing.md`. Nintendo's manual places B through Right in `$4219` D7..D0, A/X/L/R in `$4218` D7..D4, and four reserved zeros in D3..D0. The 16-bit serial/auto report therefore contains 12 button bits plus four zeros; SD16 connection status is separate. Later unused manual reads idling high, timestamp tie order, exact S/E edges and recurrence remain model choices. The independent core boundary oracle also checks `0x0222` mapping to auto word `0x4440`.

## Task Commits

1. **Task 1 RED:** `f965232` — failing mapped manual and auto capture assertions.
2. **Task 1 implementation:** `df93406` — timed pad queue, manual serial and auto-poll state.
3. **Task 2 integration:** `e71ce99` — installed facade delivery and guest/report replay checks.
4. **Register mapping and ADR correction:** `9083a0a` — clarify reserved/signature and source-versus-candidate facts.
5. **Same-phase test integration fix:** `bd7d3f3` — supply explicit guest input and re-derive the affected mutant set.

**Plan metadata commit:** recorded in the executor completion message after state updates.

## Files Created/Modified

- `c/core/sys.h`, `c/core/sys.c`, `c/core/sched.inc` — timed queue, capture paths, state initialization and serialization.
- `c/facade/facade.c`, `include/xkq/xkq.h` — S0 input routing and public behavior documentation.
- `tools/gen-s0.c`, `fixtures/s0/diag-s0.spec`, `fixtures/LEDGER.tsv` — generated guest capture assertions and source identities.
- `checks/s0-replay.sh`, `tests/core/core_tests.c`, `checks/core-tests.expected`, `checks/mutants.tsv` — boundaries, moved-prefix integration, explicit guest inputs and exact mutation oracle.
- `docs/decisions/phase3-timing.md`, `docs/adr/0003-scheduler-and-stall-seam.md`, `.planning/phases/03-s0-vertical-slice/03-VALIDATION.md` — source facts, candidate choices, ADR reconciliation and measured task status.
- Three retained behavioral RED records under `.planning/phases/03-s0-vertical-slice/`.

## Decisions Made

- Host API bits stay in B,Y,Select,Start,Up,Down,Left,Right,A,X,L,R order. Wire capture serializes B first; auto result word placement reverses the 12 data bits into CPU register order.
- The Nintendo manual's four reserved zeros are inside the 16-bit report. SD16 is the separate attached-controller bit; later unused read level remains a candidate assumption.
- The previous provisional 256-clock recurrence constraint is invalid alongside the chosen per-field candidate and is removed from ADR 0003. No source supports presenting it as console behavior.
- Replay uses absolute returned ticks; `time_consumed` remains a delta. The lookahead/overshoot evidence proves input delivery only for the deterministic candidate model.
- This plan does not confirm a hardware profile. G4 remains the owner checkpoint before Phase 3 exit or any profile-scoped claim.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] Added explicit input to older source-guest core tests**
- **Found during:** Final fresh unmutated core baseline.
- **Issue:** `s0_expect_guest` and `s0.view-state` still ran the expanded diagnostic without the now-required host event, causing false guest failures.
- **Fix:** Queue the fixture's `0x0A52` mask at timestamp 0 for each guest instance.
- **Files modified:** `tests/core/core_tests.c`.
- **Verification:** Fresh 133-case baseline and final 14-mutant run passed.
- **Committed in:** `bd7d3f3`.

**2. [Rule 1 - Bug] Re-derived the stale `bus-double-charge` expected set**
- **Found during:** Final mutation matrix after the guest precondition fix.
- **Issue:** The exact observed detector changed from `s0.guest-pass` to `s0.view-state`; the old checked-in set no longer described final behavior.
- **Fix:** Updated only this mutant's exact declared set and documented why; the other 13 declarations stayed unchanged.
- **Files modified:** `checks/mutants.tsv`.
- **Verification:** All 14 rows matched their exact sets; the `none` control emitted its expected survivor sentinel.
- **Committed in:** `bd7d3f3`.

**Total deviations:** 2 correctness fixes. **Impact:** Necessary to keep guest tests and mutation evidence valid after making guest input explicit; no hardware claim or new capability was added beyond the plan.

## Issues Encountered

- The first fresh core baseline caught the guest-test omissions, and the first mutation rerun caught the one stale exact-set oracle. Both were fixed and the final baseline/mutation/control chain passed.
- No packages, third-party sources or protected assets were added. No authentication gate occurred.

## User Setup Required

None. The later G4 profile confirmation remains a blocking owner decision; this plan does not ask the owner to make it early.

## Next Phase Readiness

The pad capture and public timestamp-delivery path are ready for Plan 03-12's independent rational silent-audio count work. C4 timing remains a tested candidate model, and G4 remains open. No user action is needed to continue within the authorized Phase 3 sequence.

## Self-Check: PASSED

- Summary exists at the expected phase path and its `status: complete` frontmatter is present.
- All five task commits are ancestors of the measured plan head `bd7d3f3`; the ledger reports five commits from `0a6304b`.
- The stub scan found no newly introduced placeholders, skipped tests or unrun verification.

---
*Phase: 03-s0-vertical-slice*
*Completed: 2026-11-11*
