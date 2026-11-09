# Project idea: Superfriendo

## What to build

Start a new emulator project for the Super Nintendo Entertainment System (SNES)
and Super Famicom, named **Superfriendo**. Build a dependable, high-quality
emulator core whose behavior can be understood, tested and integrated into
useful hosts. The owner wants this project to start with the strongest lessons
from existing emulator work, with efficient development and automated evidence
instead of repeated manual verification.

This seed captures direction and research. It is not a final requirement list,
API specification, feature matrix, license decision or promise of compatibility.
Use the GSD new-project workflow to create the formal project context,
hypothesis-based requirements and rolling roadmap. Keep uncertain scope and
recommendations clearly labeled.

## Why this project exists

The owner wants a new SNES emulator built using current knowledge from multiple
existing emulator projects and libfuturo: better hardware understanding,
clearer core/host boundaries, evidence-backed accuracy, responsive performance,
simple integration, low development toil and fast feedback. Future emulator
projects should repeat a relevant, source-grounded review at startup and at
milestone discussions so lessons from earlier systems improve later projects.

## North Star

- Emulate the selected SNES/Super Famicom hardware and cartridge profiles
  faithfully, with support claims tied to evidence rather than a broad
  unqualified “works” label.
- Keep machine execution reproducible and observable. Test CPU/device behavior,
  logical input, video, audio, guest progress and host integration as separate
  but connected outputs.
- Aim for strong runtime performance without sacrificing correct behavior.
  Benchmark identified workloads and optimize measured bottlenecks.
- Keep core behavior portable and independent of host device/UI concerns.
- Make building, testing, debugging, packaging and integration quick and
  repeatable, with a small dependency surface where practical.
- Grow compatibility through verified slices while retaining the broader
  quality goal. A first profile or milestone is a delivery sequence, not a
  permanent limit on the project's ambition.

## Recommended discovery and first-slice direction

Recommendation for GSD to evaluate: choose a narrow, independently verifiable
SNES profile and an end-to-end consumer path early. Include a small original
diagnostic fixture and a legally cleared playable homebrew/game scenario if
available, plus a headless runner or equivalent consumer and an install/package
proof. Expand hardware, cartridge-chip, peripheral, regional and game coverage
by a visible evidence ladder. Do not let a research-only milestone postpone the
first executable path indefinitely.

This is a sequencing proposal, not selected hardware scope. The exact CPU/PPU/
APU behavior, timing model, cartridge hardware, video/audio model, controller
set, native/browser targets, debugger/runner and first game remain for project
discovery and evidence.

## Core and ecosystem integration

The owner wants a clean core/host boundary and values libfuturo as an integration
candidate. Inspect the current libfuturo contract before deciding how to adopt
it. Its current experimental C API has instance lifecycle, content loading,
logical-button input, bounded execution, software video/audio buffers and
capability/profile data, but no SNES profile. Confirm real fit for Superfriendo's
input sampling/timing, controller devices, media/resources, save behavior,
video/audio formats and any required execution granularity. Prefer a small
adapter proof and a documented concrete gap over either a speculative API
extension or a long-lived duplicate host contract.

The core should own deterministic machine behavior. Host layers should own
physical controller discovery/mapping, file selection, wall-clock pacing,
audio/video devices, window/UI and persistent storage policy. Keep one canonical
emulation implementation if more than one adapter is later needed.

## Development and verification intent

- Use original or rights-cleared ROM fixtures. Record their source, build steps,
  exact identity and license/redistribution terms. Never assume a hash means a
  test ROM or firmware can be redistributed.
- Build an exact inventory of automated checks and make skipped/missing
  required checks fail visibly. Include malformed input, boundary conditions,
  no-input/wrong-input controls, state preservation on refusals and lifecycle
  cases when those surfaces exist.
- Make deterministic input recordings with explicit timing and fresh isolated
  emulator state. Check semantic guest progress as well as machine time,
  framebuffer bytes and raw audio samples. Hashes prove repeatability only
  unless tied to an independent oracle.
- Test the actual installed artifact/consumer and adapter, not only source-tree
  compilation. Add host/browser checks to recurring CI only if that target is
  promised and the check catches a distinct recurring failure.
- Keep a fast local/PR gate, a deeper scheduled or release lane, and a measured
  performance lane. Optimize the critical path using evidence; do not add caches
  or broad matrices without a measured reason.
- At every CI run, inspect easy, measured speed/cost improvements without
  weakening the evidence.
- At milestone close, keep main green, triage open PRs, update the rolling
  roadmap and lessons, and aim to release the exact tested artifact when its
  provenance, rights, qualification and authority are ready.

## Owner decisions and open choices

**Accepted:** project name Superfriendo; the system domain is SNES/Super Famicom;
new emulator starts and milestone discussions should reuse current cross-project
lessons; high-value verification should be automated; CI should remain useful
and efficient; milestones should end cleanly and target frequent releases.

**Not yet selected:** implementation language/build system; API/ABI and version
policy; initial hardware/region/cartridge-chip/controller profile; first
consumer/platform; libfuturo integration details; initial game/diagnostic ROM
and fixture rights; license; public/private repository and release visibility;
state/replay/debugger feature scope; performance budget; package format.

Use reversible defaults for routine implementation details. Ask the owner only
when an answer materially changes direction, authority, risk, cost or an
irreversible action. Keep public release, license, rights, physical hardware and
other true external gates explicit. Do not import libfuturo's Apache-2.0 default
or any sibling project's license as a decision for Superfriendo.

## Reference notes

Read `.planning/bootstrap/EMULATOR-DNA.md` before finalizing requirements or
roadmap. It includes a self-contained synthesis of current cross-emulator
lessons and dated public SNES test/reference sources. Check current source and
GSD configuration during the session; the references are leads and do not prove
implementation behavior or hardware accuracy.
