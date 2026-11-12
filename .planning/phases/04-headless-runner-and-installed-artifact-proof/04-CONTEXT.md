# Phase 4: Headless Runner and Installed-Artifact Proof - Context

**Gathered:** 2026-11-12
**Status:** Ready for research and planning

<domain>
## Phase Boundary

Deliver a headless file/recording runner, separately observable progress/raw video/raw
audio and semantic replay assertions, a relocatable installed package and moved
sanitized consumer, native/second-target determinism evidence, canonical hosted CI
with critical-path review, and measured emulated throughput. Requirements are
RUN-01, RUN-03, RUN-04, RUN-05, PKG-01, PKG-02, PKG-03, COR-08, FND-05, FND-06,
PRF-10. Include the explicit Phase 3 required-lane runtime carry-over.

Phase 3 is complete and verified. The original `$gsd-autonomous --from 2` request
and the owner's current `go ahead` at the Phase 3 boundary resume selected Phase 4.
That authorization includes routine local implementation, required focused builds
and tests, reviews, fixes and bounded retests without per-command approval. It
does not settle audio interpretation or hosting, acquire missing tools, renew an
exhausted full-run/performance window or change the confirmed machine model.
</domain>

<decisions>
## Implementation Decisions

### Inherited scope and evidence
- **D4-01:** Retain the canonical C17/CMake machine, experimental xkq facade and
  source-built original S0 diagnostic. Reuse the real replay/installed-consumer
  implementation; do not create a second emulator or a parallel replay parser.
- **D4-02:** G4 confirms the exact bounded NTSC/LoROM/no-chip/no-SRAM/port-1 model.
  Retain model-not-qualified, no hardware/game/audio-accuracy claim, counted silent
  stereo, labelled APU-port shortcut and IPL not executed. New peripherals,
  geometry, full audio and a browser claim remain outside this phase.
- **D4-03:** Preserve semantic guest assertions separately from progress, video and
  audio hashes. A second-target match is a determinism control only. Silent S0
  cannot prove nonzero waveform production: research must distinguish testing
  the audio observer with original synthetic signal controls from machine audio
  implementation, and must not silently implement or qualify Phase 7 audio.
- **D4-04:** Package proof must use a genuinely moved install and a separately built
  consumer against that install, with artifact/source/fixture/profile identity.
  Version fields stay distinct and are added only for concrete consumer needs;
  no stable ABI or public release is authorized.

### Runtime and resource stops
- **D4-05:** Preserve the measured 319.13s result above the 240s loaded ceiling;
  the owner deferred only its Phase 3 exit effect to Phase 4. Keep 150s idle /
  240s loaded numeric targets, every check/control, row timeouts, four jobs,
  fourteen semantic core mutants plus the none control and the full-run retry
  stop. No old Phase 2 or Phase 3 run allowance is renewed by planning.
- **D4-06:** Plan an explicit disposition of
  `.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md` before
  Phase 4 closes. Harness wall time and emulated throughput are separate metrics.
  Investigate attributable critical paths and duplicate work first. The prior
  829-blob batch comparison is a measured lead, not an approved production patch
  or proof that the entire overrun is recoverable. Do not add caches, workers,
  dependencies, host-readiness rules or thresholds to manufacture a pass.
- **D4-07:** During research and plan authoring/revision, use read-only source/environment
  inspections and current primary documentation; do not run builds, replay suites,
  full lanes, vectors, mutants, benchmarks or timing probes merely to prepare plans.
  This planning-period limit does not stop authorized routine Phase 4 local
  implementation, focused builds/tests, reviews, fixes and bounded retests under
  the original autonomous request and current Phase 4 go-ahead. Any new full-run
  or performance window still needs a concrete bounded proposal and actual owner
  decision; preserve the existing stop until then.

### Authority gates
- **D4-08:** G5 hosting/visibility is unresolved; git has no remote. A private GitHub
  repository is the current recommendation to evaluate, not an accepted choice.
  The connected GitHub account is szTheory. Prepare reviewable CI configuration
  and exact repository/action scope before seeking any creation/upload authority.
  Do not create a remote/repository, push, publish or spend hosted CI resources
  merely from plan creation or routine local Phase 4 approval. Local planning and
  authorized local implementation may proceed while G5 is open.
- **D4-09:** Audit available compiler/linker/runtime tools before choosing the second
  executable target. Existing wasm object compilation is not executed replay.
  Prefer already installed tools; do not install a runtime/toolchain or treat the
  superseded Rust G1 choice as blanket acquisition authority. Missing tools or
  material dependency consequences need an informed concrete decision.
- **D4-10:** Work sequentially on main; use Codex and the resolved model/effort pairs.
  Keep automated apps/tests in the background when execution begins. Preserve
  exact rights/identity/claim controls and blob-specific historical dispositions.
  No third-party content intake, license selection, public name clearance,
  sibling-repository edits or release authority is granted.

### Agent's Discretion

Routine reversible CLI flags/output layout, package layout, internal module seams,
error/refusal behavior details, original test fixtures, test decomposition and
artifact manifest design are delegated engineering choices. Derive them from the
existing real consumer and requirements. Do not turn each such choice or required
focused verification into another owner question. Record recommendations as
engineering resolutions, never as invented owner replies or risk acceptance.
</decisions>

<canonical_refs>
## Canonical References

- `AGENTS.md`, `.planning/PROJECT.md`, `.planning/REQUIREMENTS.md`, `.planning/ROADMAP.md`.
- `.planning/bootstrap/EMULATOR-DNA.md` and prior phase contexts; settled decisions
  remain authoritative within their recorded scope.
- `docs/decisions/G4-first-profile.md`, `profiles/s0-ntsc-lorom.profile`,
  `docs/decisions/phase3-timing.md`.
- `docs/decisions/phase3-runtime-gate-proposal.md`,
  `.planning/debug/phase3-required-runtime.md`, and the pending Phase 4 runtime todo.
- `.planning/phases/03-s0-vertical-slice/03-VERIFICATION.md`, `03-CLOSEOUT.md`,
  `03-SECURITY.md`, `03-VALIDATION.md`, `03-15-SUMMARY.md`.
- `docs/checks.md`, `checks/inventory.tsv`, `fixtures/LEDGER.tsv`,
  `docs/identifiers.tsv`, `include/xkq/xkq.h`.
</canonical_refs>

<code_context>
## Existing Code Insights

### Reusable Assets
- `consumer/replay.c`, `recording.c`, `expect.c`: installed consumer, strict
  timestamped recording/expectation parsing and semantic/stream assertions.
- `consumer/CMakeLists.txt`, root `CMakeLists.txt`: exported static library/header
  and real consumer importing a moved prefix; consumer programs are not currently
  the full installed runnable package required by this phase.
- `checks/build-relocate.sh`, `scripts/lib/identity.sh`: moved-prefix evidence,
  build identity and bound run outputs; preserve distinct controls.
- `checks/wasm-core-object.sh`: existing second-target compile/import guard, not
  executable cross-target replay proof.
- `scripts/check.sh`, `scripts/lane-budget.sh`, `checks/lane-budget.tsv`: canonical
  inventory and unchanged aggregate budget parser.

### Established Patterns

One host-free core, small host adapters, caller-owned buffers, transactional
refusals, exact inventories, original source fixtures, separate stream observations,
negative controls, and source/artifact/profile-bound evidence.

### Integration Points

The installed runner consumes files in the host layer and drives the existing
facade. Packaging/consumer checks prove installed bytes; cross-target execution
uses the same bounded machine/input. CI runs the canonical local command once
for each justified failure class; measured harness and throughput evidence remain
separate.
</code_context>

<specifics>
## Specific Ideas

The owner prefers the recommended engineering path and minimal routine questions.
The original `$gsd-autonomous --from 2` request and current `go ahead` after Phase 3
closeout resume selected Phase 4 through routine local implementation and required
focused verification/review/fixes. No new technical preference, audio interpretation,
tool acquisition, external authority or exhausted runtime allowance is inferred.
</specifics>

<deferred>
## Deferred Ideas

Full SPC700/DSP waveform and protected IPL execution, browser support claims,
additional machine profiles, libfuturo adapter changes (Phase 5), playable content,
public distribution, license/name clearance and releases remain separate.
</deferred>
