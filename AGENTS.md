# Working preferences

## Shared-computer automation

- Launch automated apps and tests in the background by default so the owner can
  keep working on the shared computer. Use foreground only when the specific
  check genuinely requires it, explain that need before activation, and bound
  the foreground interval. Diagnose background failures within existing limits;
  a timeout alone is not a reason to take focus. Apply this preference across
  projects and future sessions.

- Protect the owner's time over agent-side latency. Do not turn small
  assistant-side or UI-time budgets into repeated renewal questions when the
  task and app use are already authorized. Batch the necessary interaction and
  continue through the approved workflow; ask only when app state, risk,
  authority, scope, or an explicit stop materially changes. If the owner
  explicitly overrides a plan-local interaction cap, record and follow that
  override instead of asking again for the same window.
- Keep RetroArch windowed by default, including at launch. Enter full-screen
  mode only when the owner explicitly requests a full-screen test; restore
  windowed mode before handoff.
- Explain tool limits in concrete terms. Say whether the agent can perform the
  action, which exact tool or launch attempt failed, and what that prevents.
  Do not say “authorized route” when the owner's permission is already clear;
  distinguish permission from a tool/runtime restriction. Name each missing
  evidence value instead of saying only that evidence is incomplete.
- A UI-control restriction for Terminal does not restrict shell access. When
  the owner authorizes terminal work, run shell commands through the available
  command tool instead of asking the owner to run them. If a GUI app launched
  from the shell fails, report that app's concrete failure separately and
  continue with the most useful alternate check.

# Superfriendo project instructions

## Start here

This repository is at pre-GSD setup. Read `.planning/bootstrap/START-HERE.md`
before initializing or changing planning state. The bootstrap notes are
evidence and working preferences; `$gsd-new-project` owns the formal
`.planning/PROJECT.md`, requirements, roadmap and state artifacts.

The owner selected **Superfriendo** as the working name for a new Super Nintendo
Entertainment System / Super Famicom emulator. Name selection does not establish
trademark clearance. The owner selected **C17 with CMake only** for portability.
API/ABI and hardware profile remain undecided. Owner decisions of 2026-12-03
(`docs/decisions/owner-packet-batch-2026-12-03.md`): the license is Apache-2.0, chosen on its
merits and not inherited from libfuturo (chosen by the owner 2026-12-03 (Apache-2.0); counsel review not obtained).
Update 2026-12-03 (owner-direct, `docs/decisions/public-state-2026-12-03.md`): the owner made the
repository public themselves (G7) and chose the public repository name `szTheory/superfriendo`;
trademark clearance (G11) is still open and the owner's register searches are not done; code
identifiers now carry the `superfriendo` prefix and ADR 0001 is superseded (the superseding record
lands in Phase 37). The owner authorised this edit to AGENTS.md ("u can update
the agents it's public now"). Do not import libfuturo's or any sibling's license by default.
Public GitHub **pre-releases** of preview builds are authorised by the owner decision of
2026-12-10 (`docs/decisions/public-previews-2026-12-10.md`): preview artifacts only, labelled
experimental, with no compatibility, accuracy, timing or audio-fidelity claim; the Apache-2.0
license remains provisional and the name remains uncleared. Any release beyond a preview, any
stable API/ABI promise, and any compatibility claim remain unauthorised.

## Project and engineering direction

- Build the emulator in portable C17 with CMake; portability is the owner's
  stated reason for choosing C.
- The earlier G1 Rust/Cargo toolchain permission was for tracer evaluation and
  was superseded by the C17 decision. Do not treat Cargo or a firewall prompt
  about Cargo as authority to build the emulator in Rust.
- Keep the long-term quality goal ambitious and the delivery sequence explicit.
  Treat proposed features and first-profile choices as hypotheses until they
  are accepted or validated.
- Keep deterministic machine behavior separate from host files, clocks,
  controller discovery/mapping, audio devices, windowing and presentation.
  Design the consumer boundary from a real headless runner/installed consumer
  and a concrete host use case.
- Prefer one canonical machine implementation with small adapters. Evaluate
  libfuturo as an early integration candidate when current API semantics fit;
  prove a specific SNES use case before extending that contract or promising a
  qualified route.
- Prefer a small, flat dependency tree. A small understandable helper may be
  copied with provenance and maintenance ownership; adopt a dependency when it
  provides concrete value that outweighs its lifetime, platform, license and
  supply-chain cost.
- Never add commercial game ROMs, private saves, credentials or protected
  firmware to source or public CI. Use original diagnostic content or fixtures
  with explicit source, exact identity and suitable license/redistribution
  rights. A matching hash proves identity, not permission.
- Describe accuracy and compatibility by tested hardware/region/cartridge or
  peripheral profile and evidence. A green unit suite, another emulator's
  output or a repeatable hash alone does not prove hardware accuracy.
- For Libretro diagnostics, observe callback readiness at the first
  `retro_run`, since a frontend may register callbacks after game loading.
  Record controller input, video and audio as separate signals; a delivered
  input transition does not establish that the guest responded.
- Before replacing a module in a personal RetroArch installation, copy the
  exact current module into task-owned private scratch and record its size and
  SHA-256. Keep it until the post-install launch check passes; if the check
  fails, restore that exact copy and verify its hash before handoff. Never
  guess a historical module as a rollback.
- RetroArch BSV replay input is frame-scoped: absent button events read as
  released. Repeat the required individual button IDs on every replay frame,
  decode the replay independently, and pin any version-specific layout to the
  frontend build under test.
- For an end-to-end failure at a consumer boundary, keep the symptom
  layer-neutral until evidence localizes it. Where practical, run the same
  diagnostic through the headless machine, mock adapter and real frontend;
  compare guest progress, raw and converted output, input and audio separately.
  Do not attribute a frontend symptom to the core, adapter or host prematurely.
- On macOS, a GUI app launched inside the default Codex shell sandbox can abort
  in AppKit app registration before its own code runs. This is an app-startup
  sandbox boundary, not a Terminal permission problem. When a local GUI check
  is already authorized, run it with a bounded `exec_command` outside the
  default sandbox, using a task-only config, task-owned output paths, windowed
  settings, and a child-only watchdog. Do not ask the owner to type the same
  command into Terminal. If startup still fails, record the exact failure and
  use another evidence path.
- In a direct RetroArch 1.22.2 `--play-replay` run, the first core input was
  zero and `0x0a52` arrived at tick 98812; changing `input_poll_type_behavior`
  from late to early polling did not change that result. RetroArch queues replay
  startup asynchronously, so verify the actual first callback rather than
  assuming the CLI option makes input available immediately. Keep first-run
  input separate from later replay input, and do not claim a guest pass when a
  tick-zero fixture failed. The headless runner and exact-module mock remain
  the reliable semantic controls.
  `config_save_on_exit=false` may still save the isolated config; rely on
  task-local write paths and verify ordinary configuration separately.

## GSD, verification and releases

- Use Codex for OpenGSD work until the owner requests another runtime switch.
  Read the active model and effort mappings from `.planning/config.json`;
  preserve each runtime's overrides so switching between Codex and Claude is
  reversible. Resolve both model and effort before dispatching GSD agents.
- Use the owner-approved emulator bootstrap and milestone learning process in
  `.planning/bootstrap/START-HERE.md` and `.planning/bootstrap/EMULATOR-DNA.md`.
  At milestone discussions, refresh only the cross-project evidence that can
  change the decision; reuse settled findings and keep a rolling roadmap.
- Before a new milestone, reconcile the previous milestone's completed work,
  deferred items and handoff as a separate preparation step. Keep any resumed
  quick task distinct from milestone setup; when it completes, refresh stale
  status and handoff records, then start `$gsd-new-milestone` in a clean follow-on
  context. Gather the owner's goals before writing new milestone scope unless
  the owner explicitly delegates selecting and scoping the next milestone.
- At each new-milestone cycle, refresh `.planning/ROADMAP.md` as a rolling
  immediate, near-term, mid-term and long-term view. Reconcile completed work,
  deferred items, gates and new evidence; label unselected candidates as
  unscheduled. Recommend the next milestone that best advances the project's
  core value, with its rationale, tradeoffs, dependencies and owner decisions
  stated plainly. When the owner delegates selection, make and record the
  recommendation without asking them to choose again. Keep planning-milestone
  labels separate from software versions.
- Standing delegation recorded 2026-12-04: next-milestone selection and
  scoping are delegated by default. On a future `$gsd-new-milestone` invocation
  without an explicit goal, do not ask what to build; follow the roadmap refresh
  and research process above, then present the evidence-backed candidate and
  concrete scope for review. This delegation does not lift blocking-human gates
  or authorize a new dependency, hosted workflow change, physical test, release
  or implementation. Ask only for approval/adjustment of the finished proposal
  or a material unresolved owner decision.
- Owner correction recorded 2026-12-07: evaluate and choose the next milestone
  inside `$gsd-new-milestone`, after its roadmap refresh and research. A
  recommendation made before that workflow is an unscheduled candidate, not a
  preselected scope. Do not ask for ad-hoc candidate approval before the
  workflow; use its proposal review gate for the owner's selection/adjustment.
  The current save-state idea is one candidate to compare there.
- Once the owner supplies milestone goals or delegates selection, fan out
  upstream scoping across the relevant technical and stakeholder lenses.
  Consider product, design, security, architecture, build/operations and other
  domain-relevant roles; continue until additional angles stop changing the
  decision. Prefer primary, reputable sources and independent subagent research
  where authorized; compare viable paths, tradeoffs, failure modes, patterns,
  footguns, dependencies and cheap preflights. Synthesize a directionally
  strong recommendation and the upstream activities needed before phase work.
  Keep this at milestone level: downstream OpenGSD phase discussion, planning
  and execution remain their own workflows; do not pre-write phase plans or
  start implementation as part of milestone scoping. Do not research or
  schedule unselected candidate work as if it were approved scope.
- At milestone setup, first run `$gsd-new-milestone` with the selected scope to
  create formal requirements and the phase roadmap. Once those exist, the exact
  fresh-context sequence for running the full milestone autonomously is
  `/clear`, then `$gsd-autonomous`. The autonomous workflow still honors
  blocking-human gates and stops that require owner input.
- Automate useful local, integration, smoke and end-to-end checks as early as
  they give trustworthy feedback. Keep one canonical local command aligned
  with the fast required CI path. Add a CI job only for a distinct recurring
  failure class at reasonable runtime/maintenance cost. Give important checks
  meaningful negative controls and make skipped or missing evidence visible.
- At every verification or UAT step, classify each criterion and run the
  cheapest reliable automated evidence first. Execute or add focused local
  checks for facts and deterministic behavior, and record the result, source,
  and command/evidence in the UAT or verification artifact. Do not ask the
  owner to repeat a result the tools can establish. Keep one-off checks local
  unless recurrence and distinct CI value justify maintaining them. Hand off
  only judgments tools cannot resolve, such as material authority or rights
  decisions, physical-hardware observations, or genuinely user-perceived
  experience. Do not block on a blanket "does this evidence match?"
  confirmation when every item is already machine-verified; record the evidence
  as an automated UAT pass and continue to the next unresolved criterion.
  Never use automation to silently waive a blocking-human gate.
  Keep verified outcomes in the phase record and reopen them only when the
  implementation, inputs, evidence, or risk materially changes.
  See `.planning/VERIFICATION-POLICY.md` for the discoverable OpenGSD default.
- Before an expensive build, test, scan or other bounded operation, run any
  cheap consistency preflight that can catch deterministic setup mistakes
  (syntax, inventory, fixture identity, expected cases or control declarations).
  Make the expensive command run that preflight before its costly work, and keep
  the full required checks afterward; preflight is not qualification evidence.
  When work fails or exceeds its budget, inspect measured row timings and
  correct the bottleneck before repeating the long operation.
- For deterministic runs, record input timing and machine profile; observe
  machine progress, raw video and raw audio separately. Use semantic guest
  assertions alongside hashes. Verify package/consumer/host boundaries when
  those are in the claimed product scope.
- After each CI run, inspect the measured critical path for duplicate setup or
  builds and other low-risk wait/cost improvements. Keep the distinct failure
  classes and evidence intact. Measure runtime performance on identified equal
  workloads before optimizing. Before waiting on hosted CI, run the canonical
  local checks and use GitHub `act` when it can faithfully reproduce the
  relevant workflow; record any host-only gap instead of claiming local parity.
  Consider release automation with the same evidence-first approach: validate
  the exact candidate artifact locally where possible, while keeping rights,
  qualification, publication, and release authority as explicit gates.
- When using Docker, name task-owned containers, images, networks, and volumes
  with a clear `superfriendo` and task identifier. Inspect ownership before
  cleanup, remove only resources created for the task when finished, preserve
  shared resources, and verify cleanup.
- At milestone close, keep `main` green, triage open pull requests, update the
  roadmap and lessons, and target a release of the exact tested artifact when
  rights, qualification and authority are ready. Keep planning milestone and
  software version separate. If a real gate prevents release, name its owner
  and next action.
- Minimize routine questions and manual UAT. Use autonomous defaults for
  reversible implementation choices. Preserve `blocking-human` decisions for
  material product/authority/risk choices and external or physical checks that
  tools cannot perform. Never silently accept a new risk or lift an existing
  stop.

## Checker rights scans

- Name static refusal and control-result variables `reason`, not `token`; the
  rights detector treats secret-like variable names as sensitive even when the
  stored value is a harmless failure label.
- Before committing checker shell-assignment changes, run the attributable
  history scan (`checks/check-rights.sh --history`) and retain its detector
  controls. A historical false-positive disposition must match the exact blob
  hash, path, line and literal; never suppress a whole file or rewrite history.

Do not copy another emulator's timing facts, API layout, benchmark thresholds,
license or active blocker as if it applied here. Record useful new war stories
in the project's lessons and instructions so the next emulator/milestone can
apply them.
