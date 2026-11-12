# 04-06 checkpoint — complete; continue local plan 04-07

Updated 2026-11-12 after the bounded native/WASI installed-runner proof passed.

## Completed

- The native and WASI Release packages ran the same source-generated S0
  recording and expectation. Both semantic checks and run manifests passed.
- Progress, raw video, raw audio, stream descriptors and all three replay
  digests matched. Two concurrent native invocations produced separate valid
  outputs; the clean comparison and all named negative controls passed,
  including interrupted-stage and resume refusal.
- The WASI module used the pinned local SDK and Wasmtime 50.0.1 with 1B fuel,
  30 seconds, 64 MiB memory and a 120-second overall cap. Its explicit stack
  reservation is 1 MiB.
- The phase summary records the historical pass. Canonical output cleanup later
  removed the exact evidence file; partial input copies remain under
  `build/evidence/phase04-wasi-replay/run.cZ8Va0/`. No replay rerun is authorized.
  Inventory, claim, rights, static-plan, syntax and import-free core-object
  checks passed at the time.
- The local-versus-Docker DX recommendation remains local pinned SDK plus
  ordinary CMake as canonical, with Docker optional if a concrete contributor
  or CI need arises.

## Still stopped

- No full required-lane retry or throughput run is authorized by this result.
- No repository creation/upload or hosted CI was attempted. Plan 04-07 may
  finish the local workflow and controls, then stop at G5 until the owner
  selects hosting/visibility and approves the exact external payload and run.
- The profile remains a bounded software model; no hardware, game, browser or
  waveform claim follows from the matching run. The project license remains
  unselected, and SDK redistribution is not authorized.

## Next actor

The agent continues `$gsd-autonomous --from 4` at plan 04-07's local CI workflow
preparation. The agent stops before any remote write and presents the concrete
G5 decision. The owner acts only when that material choice is ready; no action
is needed for the local work now underway.
