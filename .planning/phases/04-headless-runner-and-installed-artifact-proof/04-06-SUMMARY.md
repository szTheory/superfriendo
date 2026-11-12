---
phase: 04-headless-runner-and-installed-artifact-proof
plan: "06"
status: complete
completed: 2026-11-12
---

# Plan 04-06 summary — native/WASI installed-runner proof

## Outcome

One original generated S0 workload completed through the installed C runner on
native Apple Silicon and under WASI/Wasmtime. Both runs independently passed the
guest assertions and complete run-manifest checks. Progress, raw video, raw
audio and stream-descriptor files matched byte for byte, as did the three
descriptor-inclusive replay digests. This is one determinism-control result;
it does not qualify hardware accuracy, audio waveform behavior, performance,
browser support or game compatibility.

## Implementation

- `checks/wasm-replay.sh` now builds and installs both packages from the same
  source tree, generates one original S0 workload and runs each installed
  artifact once. It enforces fresh isolated outputs, a copied read-only input
  tree, no checkout/home mounts, target-specific package validation, separate
  semantic checks, and bounded Wasmtime fuel, time and memory.
- The installed WASI runner keeps the canonical extensionless `bin/xkq-run`
  path. The C consumer exposes wasi-libc `realpath`, drops its unused
  `signal.h`, and allocates the bounded package inventory on the heap.
- Both proof builds use CMake Release mode. The WASI runner reserves a 1-MiB
  stack for PATH_MAX-sized package-path checks during bounded directory
  recursion. Wasmtime separately caps total guest memory at 64 MiB.
- `docs/runner.md` records the local SDK/CMake developer path and the bounded
  replay recipe. Docker remains optional until contributors or CI show a
  concrete need; no Docker image digest was verified.
- The `wasm-digest` row is scheduled outside the required lane because SDK and
  executable-runtime acquisition have a separate cost and support scope.

## Evidence

The historical successful run was originally recorded at
`build/check/phase04-wasi-replay/run.cZ8Va0/`. A later canonical output cleanup
removed its `evidence/evidence.tsv`; only partial input copies remain at
`build/evidence/phase04-wasi-replay/run.cZ8Va0/`. The contemporaneous summary
recorded source commit
`916906f8f2a8a5c716a81aa97c98db92a5ffbd4b`, source tree SHA-256
`bd362c742f1a5571de2b92494f2879a9488d49c085a80a86a9f49e026984919c`,
compiler/runtime identities, workload/profile hashes, commands, exit statuses,
package/run manifests and raw output hashes. The target settings were 1 billion
fuel, 30 seconds guest time, 64 MiB guest memory and a 120-second overall
check limit. Both positive runner exits were zero.

The unchanged clean comparison passed. Two concurrent native controls wrote
separate complete output trees with matching evidence. Negative controls
refused output-path collision, changed stream bytes, changed digest, wrong
workload, wrong profile, missing stream, missing completion manifest, an
interrupted staging file, any attempt to resume a run directory, missing
runtime, missing module and a trapped Wasmtime module. The existing import-free
WASM core-object guard also passed; it remains separate from executable replay
evidence.

The first executable attempt exhausted the fuel cap while hashing the
unoptimized WASI package. The next reached S0 semantic completion but trapped
during package/output memory use. Diagnosis led to CMake Release builds for
both targets, moving package inventory off the stack, and an explicit bounded
WASI stack. The final run then passed within the existing limits; no limit was
raised and no blind retry was used.

Other completed checks: `checks/wasm-replay.sh --plan-check` (synthetic/static
only), `bash -n checks/wasm-replay.sh`, `checks/inventory-lint.sh`,
`checks/claim-lint.sh`, and `checks/check-rights.sh --history` (four exact
historical dispositions, clean scan). No full required lane, performance
measurement, hosted workflow or remote operation was run.

## Remaining gates

Phase 4 remains open. Plan 04-07 can prepare and validate the local CI workflow,
but creating or uploading to a remote repository requires the G5 decision on
hosting, visibility, payload and hosted-run scope. The earlier over-budget
full-lane result and the separate throughput window remain stopped. The project
license is unselected, and the local SDK is not approved for redistribution.

## Next action

Continue with plan 04-07's local workflow preparation. Stop before any external
repository creation or upload and present the concrete G5 choice to the owner.
