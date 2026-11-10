# Engineering lessons

## Check-runner work must be measured separately from emulated throughput

2026-11-10, Phase 2 runtime-gate recovery:

- Distinct checks can still repeat identical setup. Each purity plant is an independent translation unit; checking the unchanged core once and running every plant through the same complete detector avoids recompiling that unchanged core beside every plant. Require the baseline to pass, keep all expected findings, and keep the benign-plant control.
- Batch regular-file hashes through the existing SHA tool rather than launching a digest pipeline per file. Preserve the exact sorted mode/path/content-digest definition, symlink handling, dirty/deleted behavior, and portable fallback. Compare against an independent per-file oracle with unusual filenames and executable-mode changes.
- These changes add no persistent cache, dependency, or concurrency. Focused same-environment measurements were: tree hash 0.86 to 0.07 s (identical digest); checker self-test 22.85 to 8.74 s (including added hash-contract tests); purity mutation suite 22.70 to 5.81 s (identical findings). Those are check-runner measurements, not CPU-emulation performance or hardware-accuracy evidence.
- The sandbox can deny CPU-count sysctl access, making mutation scripts choose their existing one-job fallback. Compare focused timings in the same environment and retain the actual machine/load/mode in the full-lane result. Never change the ceiling or generate load to obtain a different mode.
- An explicit one-post-fix-run authorization is consumed once. Focused validation does not renew another full-lane attempt; preserve the stop if that attempt fails.

The single approved full-lane attempt after those fixes passed all 35 checks and
35 controls in 165.24 s (idle load 7.38, 18 cores), exceeding the unchanged 150 s
limit. The leading remaining row was identity-determinism at 30 s. Keep the stop;
partial speedups do not qualify an over-budget lane or renew its retry allowance.
