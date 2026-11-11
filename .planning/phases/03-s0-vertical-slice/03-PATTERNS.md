# Phase 3: S0 Vertical Slice - Pattern Map

**Mapped:** 2026-11-10
**Files classified:** 19 candidate paths/groups; exact names for new device and diagnostic files are not locked.
**Analogs found:** 19 / 19 have a role or seam match; no existing SNES device implementation exists.

## File Classification

The phase context/research identifies existing seams and directories, not a complete new-file list. Inferred rows are candidates for planning, not locked paths.

| New/Modified File | Role | Data Flow | Closest Analog | Match Quality |
|---|---|---|---|---|
| `c/core/sys.h` | model/state contract | transform, request-response | `c/core/sys.h` | exact |
| `c/core/sys.c` | core composition | request-response, event-driven | `c/core/sys.c` | exact |
| `c/core/bus.inc` | bus/device boundary | request-response, transform | `c/core/bus.inc` | exact seam; no LoROM map |
| `c/core/sched.inc` | scheduler | event-driven, streaming time | `c/core/sched.inc` | exact seam; no SNES event set |
| `c/core/power_on.inc` | power-on utility | transform | `c/core/power_on.inc` | role match; policy is not SNES truth |
| Inferred `c/core/*.inc` device fragments | model/device | event-driven, request-response | `c/core/bus.inc`, `c/core/sched.inc` | partial |
| `c/facade/facade.c` | facade/service | file-I/O, request-response | `c/facade/facade.c` | role match; wraps diag-l0 today |
| `include/xkq/xkq.h` | consumer contract | request-response, streaming | `include/xkq/xkq.h` | role match |
| `consumer/replay.c` | headless runner | file-I/O, streaming, request-response | `consumer/replay.c` | role match |
| `consumer/expect.c` | assertion utility | transform | `consumer/expect.c` | partial; no guest verdict assertion |
| `tests/core/core_tests.c` | core test harness | request-response | `tests/core/core_tests.c` | role match |
| `consumer/tests/contract.c` | facade contract tests | request-response, file-I/O | `consumer/tests/contract.c` | role match |
| Inferred `fixtures/<diagnostic>/` source/spec and controls | fixture/source | build-time transform | `fixtures/l0/diag-l0.spec` | partial |
| Inferred `scripts/<diagnostic-generator>.sh` | build utility | transform, file-I/O | `scripts/gen-l0.sh` | role match; no 65816 emitter |
| `fixtures/LEDGER.tsv` | fixture registry | batch | `fixtures/LEDGER.tsv` | exact |
| `checks/facade-imports.sh`, `checks/facade-imports.allow` | security check/config | batch | same files | exact; strengthen first |
| `checks/core-tests.expected` | exact test inventory | batch | same file | exact |
| `checks/inventory.tsv`, `checks/inventory.ids` | canonical check inventories | batch | same files | exact |
| `checks/mutants.tsv` | negative-control inventory | batch | same file | exact; retain 14 mutants + `none` |

All named code analogs were checked with `git ls-files`; the map uses tracked source paths only.

## Pattern Assignments

### Canonical core: `sys.h`, `sys.c`, bus/scheduler/power-on fragments

**Sources:** `c/core/sys.h:7-18`, `c/core/sys.c:6-10,93-101`, `c/core/bus.inc:175-200,203-232,246-257`, `c/core/sched.inc:31-68,115-128`, `c/core/power_on.inc:38-52,73-87`.

The core contract forbids libc, heap, host callbacks, mutable globals, function pointers and aggregate copies. `sys.c` is the unity translation unit; focused implementation parts are quoted `.inc` includes. Extend `xkq_core_sys`, the marked Phase 3 bus rows and the same scheduler/stall seam. Do not make a second SNES machine in the current `l0_core.c` toy core.

```c
#include "sys.h"
#include "sched.inc"
#include "bus.inc"
...
#include "power_on.inc"
#include "cpu_tables.inc"
#include "cpu_modes.inc"
#include "cpu_exec.inc"

if (sched_before_access(s, cost) == 0u) return bus_refused_read(s);
uint64_t start = bus_start(s);
...
s->clock = start + (uint64_t)cost;
s->accesses += 1u;
bus_trace(s, start, a, pins & ~XKQ_PIN_WR, w1, cost, stall);
sched_after_access(s);
```

CPU, DMA and device accesses must share the bus boundary so cost, latch ownership, trace, time and stalls remain coherent. Use the monotone `xkq_core_bus_hold` seam for DMA holds; add device synchronization to the canonical scheduler. Derive event ordering with the original diagnostic and record it in the scheduler ADR.

Power-on currently derives each region from a seed/tag and initializes every state field. State serialization in `c/core/sched.inc:159-194` and `c/core/cpu_exec.inc:604-653` writes fields explicitly in little-endian order. Keep per-instance mutable emulation state in `xkq_core_sys`; keep ROM bytes, host pointers, allocators, recordings and output buffers outside serializable state. The existing phase modulus is a model constant, not a selected SNES profile value.

### Facade, loading, and outputs: `c/facade/facade.c`, `include/xkq/xkq.h`

**Sources:** `c/facade/facade.c:16-20,80-99,128-177`; `include/xkq/xkq.h:29-82,150-160`.

The facade owns an allocator, an immutable content copy and its machine state. Its load order is borrowed-input validation, allocation, copy, pointer swap, old-copy free, then power-on; refusal/allocation failure leaves the active session unchanged. Reuse this transactional ownership/status/refusal pattern for LoROM, but replace the current `xkq_core_l0_*` binding with the canonical SNES core. The existing L0 validator only accepts a fixed 32-byte toy format; it is not a cartridge-header parser.

```c
why = xkq_core_l0_validate(bytes, size); /* borrowed bytes, before allocation */
if (why != NULL) { ... return XKQ_UNSUPPORTED; }
copy = (uint8_t *)hook_alloc(&m->alloc, XKQ_L0_CONTENT_SIZE);
if (copy == NULL) return XKQ_RESOURCE_EXHAUSTED;
memcpy(copy, bytes, XKQ_L0_CONTENT_SIZE);
old = m->content;
m->content = copy; /* swap: nothing before this line is observable */
if (old != NULL) m->alloc.free(m->alloc.ctx, old, XKQ_L0_CONTENT_SIZE);
```

The header promises opaque instances, caller-serialized calls, static refusal IDs and pull/copy-out descriptors. The facade's video/audio readers support size query, capacity refusal and descriptor-zeroing before copy. Extend the experimental contract deliberately for region/field and actual master clocks; never assume a fixed frame length. No public ABI promise exists.

### Headless runner and semantic observations

**Sources:** `consumer/replay.c:164-229,231-321`, `consumer/expect.c:243-268,284-332`.

The runner timestamps input, advances bounded chunks, reads outputs via size-query then copy, and hashes progress, video and audio under separate domains. It evaluates semantic expectations before printing digests. Keep the good and deliberately failing guest diagnostic under the same runner; compare progress, raw video and raw audio separately. Hashes supplement, rather than replace, semantic checks.

```c
st = xkq_advance(m, units, &p);
...
st = xkq_read_video(m, &vd, NULL, 0u, &needed); /* size query */
...
st = xkq_read_video(m, &vd, buf, needed, &needed);
...
if (judge && expect_evaluate(ex, stdout) != 0u) {
  printf("FAIL-REASON: l0.assertions\\n");
  return 1;
}
digest_print("progress", &dig_progress);
digest_print("video", &dig_video);
digest_print("audio", &dig_audio);
```

**Gap:** Current `xkq.h` has no guest WRAM/status read, and current expectations cannot assert a guest PASS/FAIL word. Plan a narrow guest-visible result contract before claiming the installed headless consumer asserts it; white-box core inspection does not prove that boundary. Do not reuse L0's toy frame/tick rule, generated waveform or sample values for SNES output.

### Original diagnostic and tests

**Sources:** `fixtures/l0/diag-l0.spec:1-5,23-33`, `scripts/gen-l0.sh:1-16`, `fixtures/LEDGER.tsv:1-10`, `tests/core/core_tests.c:1-28,129-138,2753-2774`, `checks/core-tests.expected:1-3`, `consumer/tests/contract.c:301-335,910-927`.

- Keep readable original diagnostic source/spec in-repository and generate bytes during build/check; record source, generator, identity, rights and exact output in `fixtures/LEDGER.tsv`. The L0 generator is only a 32-byte encoder, not an assembler or guest-code template. Do not install a new toolchain or add ROM/firmware assets.
- Core tests use independent assertions and a checked bus-read helper. They link the built library and do not include `.inc` files or recompile core sources (`tests/core/CMakeLists.txt:1-9`).
- `checks/core-tests.expected` is an exact sorted list (111 current cases); add each new case name alongside its implementation. Each required new check also needs a `checks/inventory.tsv` row and corresponding `checks/inventory.ids` entry.
- Preserve meaningful refusal, allocation-failure, failed-load-preserves-session, two-instance isolation, repeatability and failing-diagnostic controls. Keep the existing 14 core mutants plus `none`; targeted semantic cases do not silently increase that cap.
- `checks/l0-replay.sh` is the pattern for asserting semantic expectations precede exactly three separate repeatability digests; `checks/refusal-twin.sh` demonstrates refusal leaves two sessions identical; `checks/l0-controls.sh` requires exact failed assertion sets and rejects vacuous mutations. Adapt semantics, not L0 expected values.

## Shared Patterns

### Required facade import guard before expansion

**Sources:** `checks/facade-imports.sh:1-22,129-162,173-183`; real defined debug symbol `xkq_core_debug_set_flat` at `c/core/sys.c:74-79`.

Do this predecessor before any facade expansion. The current checker accepts any `xkq_core_*` undefined symbol when the core object defines it, which includes internal debug hooks. Add a permissible-core import ratchet or reject debug imports explicitly, and plant a reference to `xkq_core_debug_set_flat`; require the new rule to reject it. Retain the existing `printf`, `clock_gettime`, host-import and facade-section controls.

### CMake, purity, and wasm closure

**Sources:** `CMakeLists.txt:3-8,42-69`, `c/core/sys.h:7-18`, `checks/core-purity.sh:2-10`, `checks/wasm-core-object.sh:2-20,87-119`.

```cmake
add_library(xkq_core OBJECT c/core/l0_core.c c/core/sys.c)
add_library(xkq STATIC c/facade/facade.c $<TARGET_OBJECTS:xkq_core>)
...
add_subdirectory(tests/core)
```

Keep the implementation C17 with extensions off and the canonical SNES code in the `sys.c` unity root plus `.inc` fragments. New `.inc` files need no standalone CMake source entry. Preserve the freestanding/no-import/no-mutable-global codegen rules; wasm32 `-mcpu=mvp` rejects every undefined core import and has planted import controls. Tests link `xkq`, not core sources. Keep build outputs outside source and the four-job cap.

### Profile and claims

G4 remains open: keep hardware revision, exact timing, SMP/DSP ratio/phase and SNES power-on values explicit until the concrete profile record is confirmed. Make no profile-scoped accuracy/compatibility claim before then. C17 is settled; do not add dependencies or toolchains in this phase.

## No Analog Found

| File/feature | Role | Data Flow | Reason |
|---|---|---|---|
| SNES cartridge/PPU/DMA/joypad/IRQ/audio behavior | model/device | event-driven, request-response | No SNES implementation exists; extend canonical bus/scheduler and prove ordering/counts with the original diagnostic. |
| Guest PASS/FAIL observation in the installed consumer | API/consumer | request-response | Current facade has no guest WRAM/status readback; define a narrow guest-visible contract. |

## Metadata

**Analog search scope:** tracked `c/core`, `c/facade`, `include/xkq`, `consumer`, `tests/core`, `checks`, `scripts`, `fixtures`, root CMake and Phase 3 context/research.
**Pattern extraction date:** 2026-11-10
