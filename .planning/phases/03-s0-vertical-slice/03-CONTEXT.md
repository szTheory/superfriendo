# Phase 3: S0 Vertical Slice - Context

**Gathered:** 2026-11-11
**Status:** Ready for research and planning

<domain>
## Phase Boundary

An original, in-repository-source LoROM diagnostic runs on the integrated machine
and reports PASS/FAIL through guest-visible state a headless assertion checks.
The slice includes cartridge loading, CPU/bus/WRAM, master-clock timeline,
NMI/vblank/IRQ, basic DMA, minimal PPU output, one joypad, and silent audio with
correct sample counts. All eleven Phase 3 requirements and the existing five
roadmap success criteria remain in scope. Phase 2 is complete and verified.
</domain>

<decisions>
## Implementation Decisions

### First target — owner-selected scope
- **D-01:** The owner accepted the proposed first implementation target by replying
  `follow ur recs`: NTSC timing model, LoROM mapping, no enhancement chip or SRAM,
  one standard controller on port 1, initial 256×224 non-interlaced video, and
  explicitly labelled silent audio with correct sample counts. This selects the
  bounded initial target; it does not promise game compatibility or hardware accuracy.
- **D-02:** G4 remains open for the concrete tested profile record before any
  profile-scoped claim or Phase 3 exit. The accepted initial target does not
  silently confirm unresolved hardware revision stance, exact timing values,
  SMP/DSP ratio or power-on phase. Derive technical fields from primary evidence
  and diagnostics, then present the concrete record at that genuine boundary.
- **D-03:** Use original diagnostic content built from repository source. The silent
  slice executes no protected IPL; label its APU-port shortcut in output and claims.
  Full SPC700/DSP audio and the later IPL decision remain in their roadmap phases.

### Evidence and inherited contracts
- **D-04:** Preserve the canonical C17/CMake implementation, host-free deterministic
  core, per-access bus accounting, driven-mask/latch ownership, seeded power-on
  discipline and same-core scheduler/stall seam established in Phase 2. Extend
  existing ADRs explicitly when integration needs a new rule; do not silently
  change the meaning of existing CPU/vector contracts or bless changed goldens.
- **D-05:** The original diagnostic needs a semantic guest PASS/FAIL assertion plus
  separate progress, raw video and raw audio observations. Hashes supplement those
  assertions. Include a genuinely failing diagnostic variant, loader refusal cases,
  two-instance isolation and same-input repeatability. Frames remain self-describing;
  fixed initial geometry does not permit a fixed frame-length assumption.
- **D-06:** Keep fixture provenance, identity records, exact inventories and meaningful
  negative controls. The pinned 65816 fixture's G3 approval is settled; other
  third-party fixtures still need separate approval. Optional external CPU ROMs
  are unnecessary for this slice. Keep the existing 14 core mutants plus the none
  control; do not remove controls or raise that cap silently as new tests are added.

### Required security predecessor
- **D-07:** Fold the transferred facade debug-import guard into this phase BEFORE
  any facade expansion. Current facade/header exposes no debug hook, but the
  import checker accepts any defined core symbol. Add an explicit permissible-core
  import ratchet or debug-import rejection and a planted reference to a real defined
  debug hook that the old checker misses and the new checker rejects. Retain all
  existing host-import and section controls. Accountable implementation/verifier
  work is tracked in the pending todo and Phase 3 roadmap prerequisite.

### Execution and engineering discretion
- **D-08:** Work on main sequentially as configured; no worktree or runtime switch.
  All automated apps/tests default to the background. Preserve the four-job cap
  and specific retry/resource limits. Approval includes required local tests,
  reviews, fixes and bounded retests; do not invent a new permission gate for each
  command or because a command takes time. An added readiness heuristic is advisory,
  not a substitute for the actual approved gate. Historical Phase 2 allowances are
  consumed and are not renewed by starting this phase.
- **D-09:** Reuse the current validated implementation and real consumer contracts;
  make the original headless diagnostic the tracer before expanding peripheral
  behavior. Resolve frame-boundary choice C3, input expansion C4, timing ratios and
  power-on phase autonomously through primary-source research and diagnostics as
  the roadmap directs. Numeric implementation details are not new owner questions
  unless they change scope, authority, risk, cost or a required boundary.

### Agent's Discretion
Architecture/module seams, original diagnostic generator/assembly method, exact
internal API shape, narrow minimal PPU features needed by the diagnostic, event
ordering and bounded scheduling implementation, refusal tokens, test decomposition,
and performance remedies are engineering decisions within the approved scope.
Prefer a flat dependency tree; use existing tools and independent original helpers.
Do not install a new toolchain/dependency, copy emulator code or promise a public ABI
under this delegation. Research cost and reversibility before freezing new seams.

### Folded Todos
- `.planning/todos/pending/2026-11-11-reject-facade-debug-hook-imports.md` — required
  predecessor of facade expansion, carried from the Phase 2 security audit.
</decisions>

<canonical_refs>
## Canonical References

### Scope and engineering policy
- `AGENTS.md` — standing collaboration, rights, deterministic-core and background-execution policy.
- `.planning/PROJECT.md` and `.planning/REQUIREMENTS.md` — accepted project direction and eleven Phase 3 requirements.
- `.planning/ROADMAP.md` — Phase 3 boundary, success criteria, G4 and the transferred facade guard prerequisite.
- `.planning/bootstrap/EMULATOR-DNA.md` — transferable engineering lessons; refresh only unresolved evidence.
- `docs/decisions/phase3-initial-target-proposal.md` — exact owner-selected initial target and its limits.

### Existing contracts and evidence
- `docs/adr/0002-bus-contract.md` — packed bus values, latches, costs, holds and trace boundary.
- `docs/adr/0003-scheduler-and-stall-seam.md` — time units, quantum, catch-up, policies and future sync points.
- `docs/cpu/design.md` — CPU semantics, provenance and model limits.
- `docs/power-on.md` and `docs/power-on.tsv` — explicit seeded policy and known/unknown/unmodelled regions.
- `include/xkq/xkq.h` — experimental installed consumer boundary and refusal/lifecycle rules.
- `.planning/phases/02-65c816-cpu-and-bus-contract/02-VERIFICATION.md` — passed foundation scope.
- `.planning/phases/02-65c816-cpu-and-bus-contract/02-SECURITY.md` — registered threats and mandatory future guard.
- `.planning/phases/02-65c816-cpu-and-bus-contract/02-VALIDATION.md` — existing test/control coverage.
- `docs/checks.md`, `checks/inventory.tsv` and `fixtures/LEDGER.tsv` — canonical evidence and asset policy.
</canonical_refs>

<code_context>
## Existing Code Insights

### Reusable Assets
- `c/core/sys.c` unity core and `sys.h`: machine state, CPU execution, power-on,
  bus and scheduling seams. No device/host work belongs outside the canonical core.
- `c/core/bus.inc`, `sched.inc`, `power_on.inc`: extend tested boundaries rather than
  creating a parallel machine. Existing flat-tail mode remains the CPU vector harness.
- `c/facade/facade.c`, `include/xkq/xkq.h`, `consumer/`: original L0 lifecycle,
  allocator/refusal and installed-artifact patterns; API is experimental.
- `tests/core/`, `checks/`, `scripts/lib/coretests.sh`: sanitizer runners,
  semantic assertions, exact mutant sets, vectors, seeded sweeps and identity records.

### Established Patterns
Caller-owned allocation in the facade, deterministic in-place core state, no host
imports/mutable globals/function-pointer dispatch in the core, scoped claims,
original generated fixtures, and explicit failing controls. Keep prior evidence
scopes honest while extending the machine.

### Integration Points
The LoROM loader and profile lead to the canonical machine; bus accesses settle
and observe timeline/PPU/register state, DMA uses the second-master seam, input
is timestamped, and the existing consumer surface evolves from a real headless use.
Research must verify ownership, bounds and serialization consequences before plans
lock them in; this context does not preselect untested memory layouts.
</code_context>

<specifics>
## Specific Ideas
The owner prefers recommended autonomous engineering choices and minimal routine
questions. The only material first-target choice was presented as a concrete NTSC/
LoROM proposal and accepted with `follow ur recs`. It is not blanket approval of
later fixture, hardware-profile, hosting, license or public-release gates.
</specifics>

<deferred>
## Deferred Ideas
Other regions/mappings, SRAM, enhancement chips, additional controllers and broader
video modes are outside this initial target unless separately scoped. Full audio,
private-scenario qualification, hosted CI, public release, license/name clearance
and sibling-repository changes remain in their respective gated phases. No new
feature was added by this discussion.
</deferred>
