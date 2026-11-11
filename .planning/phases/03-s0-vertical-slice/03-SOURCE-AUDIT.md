# Phase 3 source coverage and execution contract

This plan set covers the accepted S0 slice through a concrete late G4 owner checkpoint. Planning creates no implementation and executes no emulator tests. Execution is sequential on main: each plan depends on its predecessor; there are no same-wave file owners. No worktree, dependency/toolchain install, runtime switch, hosted CI, release or sibling-repository change is in scope.

## Dependency graph and tracer

| Plan/wave | Needs | Creates / user-observable increment |
|---|---|---|
| 03-01 / 1 | Existing real facade/core objects | A real debug-hook plant is rejected before facade expansion |
| 03-02 / 2 | Guard; existing primary-source research | Explicit timing candidates and checked pending profile |
| 03-03 / 3 | Profile candidates; existing compiler | Reproducible original guest good/fail/refusal images |
| 03-04 / 4 | Generated guest | Real reset -> canonical CPU/bus -> guest WRAM PASS/FAIL |
| 03-05 / 5 | Core guest + guard | Installed facade runs guest and copies real report; transactional loads |
| 03-06 / 6 | Public report | Existing headless runner asserts guest verdict from strict recording |
| 03-07 / 7 | Working original headless tracer | Guest-independent frames, actual clocks and C3 |
| 03-08 / 8 | Canonical timeline | Real guest vblank/NMI/IRQ observations |
| 03-09 / 9 | Frame and guest | Guest-programmed PASS/FAIL raw PPU glyphs |
| 03-10 / 10 | Shared bus/frame/PPU | DMA upload and CPU holds without lost frames |
| 03-11 / 11 | Event/guest/runner | Manual/auto pad captures and C4 boundary controls |
| 03-12 / 12 | Actual frame clock intervals | Independent rational silent sample count evidence |
| 03-13 / 13 | Complete public slice | Fresh repeat, interleaved isolation and failure-session twins |
| 03-14 / 14 | All focused evidence | Exact identity/inventory, bounded diagnostic claim, clean measured gate |
| 03-15 / 15 | Concrete tested packet | Owner G4 decision; no unattended phase exit |

Plans 03-01..03-03 are mandatory security/evidence/generated-content predecessors. Plans 03-04..03-06 are small consecutive stages of one real headless guest tracer, split to keep task ownership at five files and avoid one oversized cross-layer task. Peripheral expansion begins only after 03-06. The canonical machine is never duplicated; each stage already executes or validates its real boundary and is retained. The first task in each plan is a tracer of that plan's observable capability. Functionality beyond the proven guest expands only after the architecture is runnable.

## Multi-source coverage audit

COVERED means assigned executable work, not completed evidence.

| Source | ID | Required outcome/constraint | Plan/task | Status |
|---|---|---|---|---|
| GOAL | Phase 3 | Source-built LoROM, real guest verdict, deterministic progress/video/silent counts on integrated bus/WRAM/timeline/interrupts/DMA/PPU/pad | 03-03..03-14; gate 03-15 | COVERED |
| GOAL | SC1 | WRAM PASS and real FAIL, guest raw glyphs, no SRAM | 03-03.1,04.1,05.1,06.1,09.2 | COVERED |
| GOAL | SC2 | Header acceptance plus copier/nonpow2/ambiguous-region refusals | 03-03.1,04.2,05.2,13.1 | COVERED |
| GOAL | SC3 | Actual frame metadata/C3 and timed auto/manual capture/C4 | 03-07,03-11 | COVERED |
| GOAL | SC4 | Rational sample counts, labelled shortcut, no audio accuracy claim | 03-12,14.2 | COVERED |
| GOAL | SC5 | Fresh repeat, two instances, full profile, G4 before scoped claims/exit | 03-13..03-15 | COVERED |
| REQ | MAC-01 | Strict supported LoROM and visible generated refusals | 03-03..03-05,13 | COVERED |
| REQ | MAC-02 | Shared master timeline, scanline/NMI/vblank/IRQ, basic DMA | 03-07,08,10 | COVERED |
| REQ | MAC-03 | Port1 standard pad auto/manual capture from timed input | 03-11 | COVERED |
| REQ | MAC-04 | Guest-programmed deterministic raw PASS/FAIL framebuffer | 03-09,10 | COVERED |
| REQ | MAC-05 | Actual-frame rational silent sample counts and shortcut label | 03-12 | COVERED |
| REQ | MAC-06 | Original generated guest WRAM verdict through headless public path | 03-03..03-06,08..11 | COVERED |
| REQ | COR-02 | Interleaved independent instances without mutable aliases | 03-04,05,13 | COVERED |
| REQ | COR-03 | Same content/profile/seed/inputs, separate equal output streams | 03-06,11..14 | COVERED |
| REQ | COR-05 | Dimensions/field/region/actual elapsed clocks, variable boundary | 03-07,09,12..14 | COVERED |
| REQ | PRF-01 | All revision/timing/cart/peripheral/IPL/power-on/ratio fields | 03-02,07,08,11,12,14,15 | COVERED |
| REQ | PRF-05 | Actual late owner confirmation, no automated authority substitution | 03-15.2 | COVERED |
| CONTEXT | D-01 | Accepted NTSC/LoROM/no chip/no SRAM/port1/256x224/silent target | 03-02,04,07,09,11,12 | COVERED |
| CONTEXT | D-02 | Concrete tested G4 remains blocking before profile claims/exit | 03-02,14,15 | COVERED |
| CONTEXT | D-03 | Original source, no protected IPL, labelled shortcut; later full audio | 03-03,06,12,14 | COVERED |
| CONTEXT | D-04 | C17 canonical host-free bus/CPU/scheduler/latches/seed contracts | 03-04,07..13; every purity check | COVERED |
| CONTEXT | D-05 | Guest semantics + separate streams, genuine FAIL/refusals/repeats/isolation/metadata | 03-03..13 | COVERED |
| CONTEXT | D-06 | Provenance/identity/exact inventories/controls; 14 mutants plus none | 03-01,03,05,13,14 | COVERED |
| CONTEXT | D-07 | Real debug import guard BEFORE any facade expansion | 03-01; facade first changes in 03-05 | COVERED |
| CONTEXT | D-08 | Main/sequential/background/four jobs; resource stops and no per-command gates | All verification blocks,03-14.3 | COVERED |
| CONTEXT | D-09 | Real headless tracer then expansion; autonomous bounded C3/C4/ratio/phase | 03-02..12 | COVERED |
| RESEARCH | architecture | One canonical unity core and shared bus/hold/device events | 03-04,07..12 | COVERED |
| RESEARCH | content ownership | Immutable ROM resource outside serialized mutable state | 03-04.1/2,05.1,13 | COVERED |
| RESEARCH | consumer gap | Narrow guest report over installed opaque API, retained L0 adapter | 03-05,06 | COVERED |
| RESEARCH | source tool | Narrow original C emitter with existing compiler, no assembler install | 03-03 | COVERED |
| RESEARCH | content refusal | Bounds/overflow/size/mapping/region/chip/SRAM and transactional allocation | 03-04,05,13 | COVERED |
| RESEARCH | timing | Bounded primary investigation, model assumptions, C3/effect/event order | 03-02,07,08,10 | COVERED |
| RESEARCH | input | C4 tie/capture/busy/manual order and wrong/shifted controls | 03-11 | COVERED |
| RESEARCH | video | Narrow guest BG path, no host overlay, initialized bounded raw output | 03-07,09 | COVERED |
| RESEARCH | audio | Rational cumulative clock count/epoch/overflow, independently asserted silence | 03-12 | COVERED |
| RESEARCH | purity/portability | No callbacks/global/heap/float/mem imports; wasm MVP closure | 03-04..13 | COVERED |
| RESEARCH | seeded state | Preserve old streams; new state initialized/serialized with explicit policy | 03-04,07..13 | COVERED |
| RESEARCH | validation | Exact cases/checks, non-vacuous controls, missing/skipped evidence visible | 03-01..14 | COVERED |
| RESEARCH | profile/claims | Evidence rungs/limitations, pending versus tested versus owner confirmed | 03-02,14,15 | COVERED |
| RESEARCH | A1/A6 | Generator available tools / no assembler dependency assumption | 03-03.1 actual generator check | COVERED |
| RESEARCH | A2 | Envelope immutable view and ownership assumption | 03-04/05/13 | COVERED |
| RESEARCH | A3 | Narrow BG glyph sufficiency assumption | 03-09 real guest pixel oracle | COVERED |
| RESEARCH | A4 | Rational count/epoch assumption | 03-12 independent count oracle | COVERED |
| RESEARCH | A5 | High-level primary manual cannot settle exact hardware edges | 03-02/07/08/12/14 labelled assumptions | COVERED |
| RESEARCH | security | ASVS1 parsing, import guard, aliasing, hash-only evidence, stop at high | Unique T-03-01..23 across plans | COVERED |

Deferred regions/mappings/SRAM/chips/controllers/video breadth/full APU/protected IPL/physical hardware, optional external CPU ROMs, hosted CI, package qualification beyond the reused consumer, browser, public release, license/name and sibling-repository changes are excluded by owner decisions or later roadmap phases. They are not silently implemented or treated as missing Phase 3 work.

## Grounded execution interfaces

- Existing tracked source paths were selected from git ls-files/rg --files; no gitignored planning mirror or source copy is an input.
- New scripts are created before first use: s0-profile in 03-02.1, s0-source/gen-s0 in 03-03.1, s0-replay in 03-05.1. Their creator task runs the script after writing it. Later commands consume actual predecessors.
- Core tests link shipped xkq, never recompile/include .inc sources; exact checks/core-tests.expected updates share the task that adds each named case.
- SNES envelope is internal and costly but reversible: sys remains pointer-free serialized mutable state; the immutable ROM view is a tail resource descriptor used only in explicit SNES mode. Flat-tail and legacy bare-state contracts are retained.
- Existing checks/core-tests.sh, purity, wasm, facade-imports, sample/mini vectors and inventory commands are reused verbatim. Full CPU vectors are not per-plan checks.
- All automated tests/apps are background, CMAKE_BUILD_PARALLEL_LEVEL=4, sequential overall. Normal execution approval includes required local validation/reviews/fixes and bounded retests. Specific existing no-retry/resource stops still bind.
- New workload time is unmeasured. Keep existing row timeouts and 150s idle/240s loaded lane limits. Measure the actual critical path; correct attributable duplicate setup/builds before any policy change. No persistent cache, extra concurrency, dependency or toolchain deletion default.
- Final clean required lane is measured once and the same log is parsed for its budget. Scheduled regression is required if CPU semantics change; completed unchanged-workload evidence is reused honestly.
- Calibration observed: factor=1, sample_count=0, confidence=low. Estimates are raw projections times that factor, not self-rated confidence.

## Assumption delta decision

Detector result: detected=true (optional external CPU fixture; chosen C3 frame rule).
Primary noun: canonical machine instance governed by an explicit profile.
Decision: no-change. The instance owns all mutable emulation state; C3/C4/timing are profile rules, not a new machine identity. L0 is an explicitly named toy adapter; no second SNES core or extra external fixture is added.
Invariant planned in 03-13: each supported mode follows its explicit allocation/serialization/lifecycle contract without aliasing another instance.

## Review revision 1: research routes and bounded unions

The six research questions are now explicitly RESOLVED as planning decisions in 03-RESEARCH.md, with per-question candidate policy, accountable plan/task, closure criteria and evidence status. No technical observation, numeric calibration or owner reply is claimed complete: execution evidence and G4 remain pending under D-09/D-02. This closes the research planning gate without changing the nine unresolved raw-probe assumptions or descriptor-less prohibition status.

The wider declared file unions remain deliberate: plans 03-07..03-12 each contain two five-file tasks for one real capability and its guest/public verification path; 03-14 contains five/five/four files for identity, honest claim/profile records and the measured clean-gate packet. Each affected plan carries its concrete bounded-scope rationale. All paths stay declared; estimates remain 27k..33k against the 100k target, with no new task, feature, dependency, concurrency or dropped requirement.

## Spec-less probes

All 15 surfaced edges are dispositioned in 03-PROBE-DISPOSITION.md. Six classified edges have explicit acceptance truths/tasks. Nine unclassified rows remain flagged assumptions (not auto-dismissed/resolved); tests are assigned to investigate them. No backstop marker is needed because every classified edge has defensible explicit criteria. Two bespoke prohibitions are descriptor-less flagged-unverified in the relevant plan must_haves; they require accountable review and cannot be made green merely by asserting a nonexistent wired check.

