# Emulator engineering DNA for Superfriendo

Prepared 2026-11-09 as a self-contained input to the Superfriendo GSD kickoff.
These are synthesized engineering lessons from prior emulator development and
current libfuturo contract inspection. They are not SNES hardware facts or
accepted Superfriendo implementation decisions.

## What transfers across emulator projects

### Architecture and API

- Keep a deterministic machine core behind explicit instance, content, input,
  execution, output and error boundaries. Keep file access, wall-clock time,
  physical controllers, host audio/video devices, UI and scheduling in adapters.
- A context/instance-shaped API does not prove reentrancy or independence.
  Audit mutable globals, callback behavior, initialization, ownership and
  teardown. State what is serialized and what may run concurrently.
- Define ownership and failure behavior before exposing buffers or persistent
  media. Failed load/preflight operations should have clear effects; preserving
  the active session on refusal is often a useful contract.
- Keep API/ABI version, behavior revision, state format, persistent-save format,
  content identity and emulator profile distinct when those concepts exist.
  Do not add compatibility identifiers before a real consumer needs them.
- Build a headless runner and installed consumer early. Source-level API tests,
  adapter tests, relocation/package tests and real-host tests catch different
  failure classes.
- Evaluate libfuturo against real Superfriendo behavior. It currently offers an
  experimental C boundary with opaque instances, content, logical buttons,
  bounded execution, software video/audio buffers and capability profiles.
  It currently models input at advance start, uses a 32-bit logical-button
  mask, accepts one content byte span and supports gray8/RGB24/index8 video
  plus interleaved S16 audio. Confirm actual SNES device/timing/resource/output
  needs before adopting or proposing changes. A successful adapter build is not
  by itself a qualified SNES route.

### Accuracy, profiling and performance

- Name the supported profile and evidence. Distinguish code observations,
  documented expectations, historical test reports, software-model results,
  differential agreement and physical-hardware observations.
- Differential agreement can find disagreements but cannot select the correct
  emulator. If both paths share code or assumptions, they may share the same
  bug. Prefer source-derived vectors, independent references and original
  diagnostic programs where practical.
- Separate deterministic consistency from hardware accuracy and game
  compatibility. Use per-feature/per-profile claims; avoid “fully accurate”
  claims based only on a booting game or known game list.
- Establish correctness and a representative workload before optimizing. Hold
  outputs and test profile constant; track emulated throughput, latency,
  memory/power and CI wall time as different metrics.
- Avoid a single proxy for quality. Coverage, instruction counts, output hashes,
  frames/second, CI green rate and runtime benchmarks each prove narrow facts.

### Deterministic test and fixture design

- Prefer generated, original diagnostic fixtures in the fast project-owned
  suite. Keep generation/build inputs, fixture bytes, license/provenance and
  expected verdict separate. Confirm fixture rights before putting external
  test ROMs or firmware in public CI.
- Record logical input and timing in a deterministic movie. Start from a fresh
  machine and isolated save state. Include no-input, wrong-input and impossible
  expectation controls so a harness that ignores input or always passes fails.
- Assert meaningful guest behavior—progress, register/memory result or a
  diagnostic report—then retain frame/audio digests as regression observations.
  Repeated hashes from one implementation establish repeatability, not semantic
  accuracy.
- Test raw framebuffer bytes before UI scaling. Test raw audio/sample counts
  and PCM separately from host playback. Include enough signal assertions to
  catch silent, missing, truncated or stuck audio; a non-zero buffer alone is
  not a listening-quality check.
- Test refusal and boundary cases: malformed/oversized content, unsupported
  hardware, small/null output buffers, lifecycle order, reset/unload, independent
  instances, failed media/state restore and receiver-preservation behavior as
  those features enter scope.
- Build the artifact from source in CI and test the artifact users install.
  Bind results to source/package/fixture identity so stale binaries or caches
  cannot satisfy a new change.

### CI and release operation

- Start with one canonical local validation command that matches the required
  fast PR checks. Every CI job should catch a distinct fault class.
- Keep fast required PR checks small and offline where practical. Put long fuzz,
  broad public vectors, many-platform matrices and noisy timing comparisons in
  scheduled/release lanes until incident history shows frequent PR value.
- Use exact inventories and fail when a required test is missing, skipped,
  cancelled or lacks evidence. Give security/CI guards representative negative
  controls, not only text matching or configuration inspection.
- Measure queue/setup and critical-path time before tuning. Cache only after a
  demonstrated win and test invalidation/stale-output behavior. More parallel
  jobs can increase contention without shortening the slowest critical path.
- Inspect each CI run for low-risk, evidence-preserving wait/cost improvements.
  Fix slow duplicate work only when measured; do not remove a distinct test to
  make a dashboard green.
- At milestones, verify exact final source and package, keep main green, triage
  pull requests, update lessons/roadmap and release from the tested commit when
  release readiness permits. GSD milestone numbers and software release
  versions are separate.

## Super Nintendo research leads

The SNES has a larger behavior surface than a single CPU interpreter: graphics,
audio, DMA/timing, cartridge mapping and optional cartridge chips/peripherals
affect compatibility. Let the project research those exact boundaries against
primary documentation and qualified test material instead of importing timing
facts from NES, Atari, Game Boy or PlayStation projects.

- [SNESdev emulator test index](https://snes.nesdev.org/wiki/Emulator_tests),
  accessed 2026-11-09: community-maintained index of candidate CPU, PPU, input
  and general test ROMs. It helps build a test inventory; it is not a universal
  accuracy oracle and does not grant each ROM a redistribution license.
- [bsnes Accuracy profile notes](https://github.com/libretro/docs/blob/master/docs/library/bsnes_accuracy.md),
  accessed 2026-11-09: project documentation contrasts accuracy, balanced and
  performance profiles and lists content/special-chip/region details. This is
  an implementation's published claim, not an official Nintendo hardware
  specification or independent proof.
- [snes-rust](https://github.com/takahirox/snes-rust), accessed 2026-11-09:
  public experimental SNES emulator prior art. Its docs show one way to combine
  source-built diagnostics, component-specific timing/PPU/APU tests,
  deterministic input-driven scenarios, an actual browser/WASM smoke test and
  careful fixture provenance. Use the testing ideas as examples; its reported
  status and results do not qualify Superfriendo.

Recheck current source and terms before relying on these leads. Independently
verify third-party fixture licensing; do not bundle content just because a
reference page lists it.

## Practices that did not transfer

Do not copy another system's CPU/device timing, bus mapping, profile names,
public struct layout, benchmark thresholds, license, chip implementations or
release gates. Do not copy a mature project's full evidence bureaucracy into a
new codebase. Schwaystation was an early PS1 test-card/package skeleton in the
reviewed source snapshot; its planned timing architecture was not implemented
evidence. A sibling's open blocker or release stop belongs to that project.

Keep only machinery with a named user risk or repeated failure behind it. Add a
new test, workflow job, dependency, state field or formal gate when it closes an
observable gap, not to increase counts.
