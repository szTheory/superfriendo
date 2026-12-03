# Working preferences

## Shared-computer automation

- Launch automated apps and tests in the background by default so the owner can
  keep working on the shared computer. Use foreground only when the specific
  check genuinely requires it, explain that need before activation, and bound
  the foreground interval. Diagnose background failures within existing limits;
  a timeout alone is not a reason to take focus. Apply this preference across
  projects and future sessions.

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
identifiers stay `xkq` per ADR 0001. The owner authorised this edit to AGENTS.md ("u can update
the agents it's public now"). Do not import libfuturo's or any sibling's license by default; no
release, tag or binary distribution is authorised.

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
  context. Gather the owner's goals before writing new milestone scope.
- Automate useful local, integration, smoke and end-to-end checks as early as
  they give trustworthy feedback. Keep one canonical local command aligned
  with the fast required CI path. Add a CI job only for a distinct recurring
  failure class at reasonable runtime/maintenance cost. Give important checks
  meaningful negative controls and make skipped or missing evidence visible.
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
  workloads before optimizing.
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
