---
phase: 01-executable-foundations-and-language-tracer
plan: 08
subsystem: facade-contract-tests
tags: [c17, ctest, refusal-atomicity, allocation-failure-injection, counting-allocator, lifecycle-contract]
requires: ["01-04", "01-05", "01-07"]
provides:
  - "xkq-contract subcommands refusal-twin, alloc-sweep and case NAME (one lifecycle or buffer-contract case each)"
  - "required rows refusal-twin and alloc-injection, each with a passing negative control"
  - "17 inventoried contract_ CTest names enforcing the header's behavioural contract"
affects: [01-09, 01-12, 01-13]
requirements-completed: [PRF-04, COR-01]
tech-stack:
  added: []
  patterns: ["twin-machine comparison of progress, video and audio plus allocator counters", "ordinal-window allocation-failure injection with an injected-count witness", "--expect-fail TOKEN inversion for in-CTest controls"]
key-files:
  created:
    - checks/refusal-twin.sh
    - checks/alloc-injection.sh
  modified:
    - consumer/tests/contract.c
    - consumer/CMakeLists.txt
    - checks/tests.expected
    - checks/inventory.tsv
key-decisions:
  - "Ordinals are counted per window: hook_arm resets the alloc-call counter right before the swept call, so ordinal n means the n-th allocation inside that one create or load"
  - "A sweep is only trusted if the hook proves it injected (hook.injected advanced by exactly one per swept ordinal); a hook that never fails, or a call with no allocation, is alloc.no-failure-observed"
  - "The never-free hook withholds only its accounting; it still releases the memory, so the control itself leaks nothing"
  - "Twin snapshots compare each member separately (statuses, progress, descriptors, bytes), never struct padding"
metrics:
  duration: "about 55 min"
  completed: 2026-11-09
status: complete
actuals:
  tokens: 14200
  tasks: 3
  commits: 3
plan_head_before: 9b0091e34da714802ccad6ed23cf2d48e84b544b
plan_head_after: fcfba4c7473a3368dc6416a3c08cf3e58a52d384
---

# Phase 1 Plan 08: Refusal atomicity, allocation-failure injection and lifecycle contract Summary

The facade's behavioural contract is now enforced from the relocated, sanitized consumer: refused loads and an unknown profile leave a twin-compared session byte-identical, every allocation ordinal inside create and load fails cleanly with live bytes back at baseline, and the lifecycle and buffer rules are 14 named CTest cases. `scripts/check.sh --lane required` ends `CHECK RESULT: PASS (13/13 required, 13 controls, lane=required)`.

## What was built

- **Task 1 (tracer, 160c649): refusal twin.** `xkq-contract refusal-twin --content PATH [--diverge-control]`. Twins A and B load the generated diag-l0 content (seed `0123456789abcdef`), queue state 0001 at tick 2 and advance 8 ticks in 4-tick steps. A then gets each refused load: truncated (31 bytes), oversized (33), ROM-shaped blob (32768 bytes with a complement/checksum pair at 0x7FDC..0x7FDF, original filler), bad magic, kind 2 and reserved non-zero. Required per cause: status UNSUPPORTED (or INVALID_ARGUMENT), the exact static refusal id (`content.size` x3, `content.magic`, `content.kind`, `content.reserved`), unchanged hook counters (a refused load makes zero hook calls), and identical progress, copied-out video (descriptor and bytes) and audio from both machines after 8 more ticks. Also: unknown profile gives UNSUPPORTED/`profile.unsupported`, `*out` untouched, zero allocations, and prints `refused: profile.unsupported requested=unknown-profile supported=diag-l0`; a refused load on an unloaded instance leaves advance, set_input and both reads at BAD_STATE, and a later good load still works. Eight `CASE NAME ok` lines. `--diverge-control` makes A load a valid variant (ticks_per_frame 8) at the refusal point; the comparison fails with `refusal.state-changed`, exit 1.
- **Task 2 (4056e0a): allocation-failure sweep.** `xkq-contract alloc-sweep --content PATH [--hook counting|never-fail|never-free] [--expect-fail TOKEN]`. Step 1 observes N_create=1 and N_load=1, proves advance, set_input and every read leave all four hook counters (calls, allocs, frees, live) untouched (D-34) and that destroy returns live bytes to 0. Step 2 fails each create ordinal (RESOURCE_EXHAUSTED, `*out` NULL, balance unchanged). Step 3 fails each ordinal of a second load on a running session and compares it with a twin that never saw the call. Prints `ORDINAL create 1 ok` and `ORDINAL load 1 ok`. `--hook never-fail` reports `alloc.no-failure-observed`; `--hook never-free` reports `alloc.leak` (the CTest case `contract_alloc_never_free_detected` passes only on that token).
- **Task 3 (fcfba4c): lifecycle and buffer cases.** 14 cases, one `add_test` each: destroy(&NULL) OK, destroy(NULL) INVALID_ARGUMENT and pointer cleared, NULL allocator and NULL hooks, advance before load, video before a frame, size query (hand-derived 1024 and 532 bytes), NULL buffer with capacity, too-small buffers (0xEE-filled destination and sentinel-filled descriptor untouched), idempotent reads (tall frame, lit cells, tone), set_input past/ordering, port and state range, full queue, advance units 0/65/UINT64_MAX, status names. Out-params on every failure are pre-filled with a sentinel and compared afterwards.
- Wave gate: `scripts/check.sh --lane required` passes 13/13 with 13 controls; `consumer-ctest` runs 36 tests matching `checks/tests.expected`, none skipped.

## Verification that the tests can fail

Facade mutations were applied to a working copy, run, and reverted (`git checkout -- c/facade/facade.c`; the facade is unchanged by this plan):

| Mutation | Result |
|---|---|
| refused load bumps `core.frames` | `refusal.state-changed` |
| destroy does not free the content copy | `alloc.leak` |
| failed load allocation resets the core | `alloc.session-changed` |
| too-small buffer rule disabled | `contract_read_too_small` fails |

## Deviations from Plan

None to code behaviour: no facade or core gap was found, so `c/facade/facade.c` and `c/core/l0_core.c` are untouched (both appear in the plan's `files_modified` as "fix if exposed"). Task 3 is marked `tdd="true"`, but every case passed against the existing facade on the first run, so there was no red phase to commit; the mutation table above is the evidence the cases are not vacuous.

### Plan interpretations (not deviations)

- **Name versus status:** `contract_set_input_queue_full_bad_state` is the plan's name, but the header (the contract the test enforces) makes a full queue RESOURCE_EXHAUSTED, as 01-04 decided. The test asserts RESOURCE_EXHAUSTED; the name is kept because it is a named artifact of this plan. Likewise `contract_set_input_port_unsupported` asserts INVALID_ARGUMENT for port != 0 or state > 0xFFFF per the header ("a value is out of range"). The header text was not changed.
- **Extra CTest name:** `contract_refusal_twin` was added (not in the plan's CTest list) so D-37's "free once the consumer exists" holds for the twin test too; it is inventoried.
- **Ordinal counts:** create and load each make exactly one allocation, so the sweep covers ordinals 1 only. The harness derives the counts by observation, so a future second allocation is swept automatically.
- **Hook counter after refusal:** refused loads are additionally required to make zero hook calls (stronger than "live bytes unchanged").

## Names added (for plan 01-12's registry check; registry rows were NOT edited)

- Check ids: `refusal-twin`, `alloc-injection` (inventory rows added after `poison-differential`, in that order).
- Tokens: `refusal.state-changed`, `refusal.wrong-id`, `refusal.cases`, `refusal.run`, `refusal.control-passed`, `alloc.no-failure-observed`, `alloc.leak`, `alloc.status`, `alloc.session-changed`, `alloc.reads-allocate`, `alloc.cases`, `alloc.run`, `alloc.control-passed`, `alloc.expected-failure-absent`, `contract.NAME` (lifecycle cases), `contract.snap`, `contract.setup`. Output markers: `CASE NAME ok`, `ORDINAL create|load N ok`, `REFUSAL-TWIN ok`, `ALLOC-SWEEP ok`, `OBSERVED`, `EXPECTED-FAIL: TOKEN`.
- Subcommands and flags of `xkq-contract`: `refusal-twin`, `alloc-sweep`, `case`, `--diverge-control`, `--hook`, `--expect-fail`.
- CTest names: `contract_refusal_twin`, `contract_alloc_sweep`, `contract_alloc_never_free_detected`, `contract_destroy_null_ptr_ok`, `contract_destroy_null_invalid`, `contract_create_null_allocator_invalid`, `contract_advance_before_load_bad_state`, `contract_video_before_frame_bad_state`, `contract_read_size_query`, `contract_read_null_with_capacity_invalid`, `contract_read_too_small`, `contract_read_idempotent`, `contract_set_input_past_invalid`, `contract_set_input_port_unsupported`, `contract_set_input_queue_full_bad_state`, `contract_advance_units_invalid`, `contract_status_names`.
- Not new: `xkq-contract` is still unregistered as a `consumer_binary` row (noted in 01-04).

## Authentication gates

None.

## Known Stubs

None.

## Threat Flags

None beyond the plan's threat model. T-01-15 (validate before allocate, swap after copy) is proven by the twin and the zero-hook-call requirement; T-01-16 by the full ordinal sweep and the counting-hook leak oracle (with the never-free control); T-01-17 by sentinel-filled out-params checked on every failure path.

## Self-Check: PASSED

- Created and modified files exist: `checks/refusal-twin.sh`, `checks/alloc-injection.sh`, `consumer/tests/contract.c`, `consumer/CMakeLists.txt`, `checks/tests.expected` (17 `contract_` names), `checks/inventory.tsv` (rows `refusal-twin`, `alloc-injection`).
- Commits 160c649, 4056e0a and fcfba4c are ancestors of HEAD.
- `grep -c '^contract_' checks/tests.expected` is 17; no file sets `detect_leaks=1` (only prose in older scripts and the research notes mention it).
- `build/` is git-ignored and is removed before return; STATE.md and ROADMAP.md untouched.
