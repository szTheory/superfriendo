# Engineering lessons

## Check-runner work must be measured separately from emulated throughput

2026-11-10, Phase 2 runtime-gate recovery:

- Distinct checks can still repeat identical setup. Each purity plant is an independent translation unit; checking the unchanged core once and running every plant through the same complete detector avoids recompiling that unchanged core beside every plant. Require the baseline to pass, keep all expected findings, and keep the benign-plant control.
- Batch regular-file hashes through the existing SHA tool rather than launching a digest pipeline per file. Preserve the exact sorted mode/path/content-digest definition, symlink handling, dirty/deleted behavior, and portable fallback. Compare against an independent per-file oracle with unusual filenames and executable-mode changes.
- These changes add no persistent cache, dependency, or concurrency. Focused same-environment measurements were: tree hash 0.86 to 0.07 s (identical digest); checker self-test 22.85 to 8.74 s (including added hash-contract tests); purity mutation suite 22.70 to 5.81 s (identical findings). Those are check-runner measurements, not CPU-emulation performance or hardware-accuracy evidence.
- The sandbox can deny CPU-count sysctl access, making mutation scripts choose their existing one-job fallback. Compare focused timings in the same environment and retain the actual machine/load/mode in the full-lane result. Never raise the ceiling or generate load merely to reclassify an over-budget run. A separately labelled load test must document its stressor and stay within the approved worker cap.
- An explicit one-post-fix-run authorization is consumed once. Focused validation does not renew another full-lane attempt; preserve the stop if that attempt fails.

The single approved full-lane attempt after those fixes passed all 35 checks and
35 controls in 165.24 s (idle load 7.38, 18 cores), exceeding the unchanged 150 s
limit. The leading remaining row was identity-determinism at 30 s. Keep the stop;
partial speedups do not qualify an over-budget lane or renew its retry allowance.

## Identity checks can overlap without sharing their build products

A subsequent owner-approved pass measured identity-determinism at 28.39 s serial,
18.75 s with two independently built mini lanes overlapping, and 15.26 s after
removing a duplicate sanitized-library rebuild in each relocation control. Every
mini lane still performs its four real checks and four controls, and both records
match across 54 keys. Each worker uses serial CMake builds; there are at most two
compiler jobs and the project cap remains four. Supervision must collect both
statuses, reject missing/empty/reconciled records, and cancel/reap both workers.

A relocation control may use only its own successful positive check's sanitized
build, bound to that runner ID and source-tree digest. It still reconfigures and
rebuilds through CMake and installs to a separate prefix before testing the wrong
prefix refusal. Cross-run/tree reuse, standalone feedback, alternate sources, and
poison probes build freshly. This preserves independent mini-lane artifacts and
avoids introducing a cross-run cache. Keep per-leg records/timings for inspection.

The identity-pass full lane subsequently passed 35/35 checks and 35 controls in
166.86 s under the ordinary loaded ceiling of 240 s (load 14.76, 18 cores).
The identity row took 9 s. This establishes the actual loaded-budget result;
no additional idle full-lane qualification is implied. Keep focused timings,
full-lane row timings, host load, and applicable budget distinct in reports.

GSD-generated `.planning/state.json` is workflow output: update it with normal
handlers and reconcile it with the roadmap rather than restoring a stale snapshot.
Before a planned clean-tree gate, review and separately commit already-approved
runtime preferences; do not hide them, relocate tracked instructions, or repeatedly
ask for approval of the same settings. These are bookkeeping choices, not new
hardware-profile or release decisions.

## Inspect platform byte formatting before spending a bounded retry

2026-11-10, Phase 2 symlink identity review: shell command substitution strips
trailing LF bytes, but piping default `readlink` output is not sufficient on macOS.
Its default formatter adds an LF only when one is absent, so targets ending in
zero and one LF produce identical output. A raw Git-blob oracle exposed this in
the focused regression. An isolated byte diagnostic confirmed that `readlink -n`
preserves targets with zero, one and two trailing LFs; that is the corrected
fix. The subsequent owner-authorized regression passed native and portable paths,
including zero, one and two target-ending LF bytes.

Before a retry with an explicit cap, inspect the installed tool's semantics and
capture the smallest byte-level diagnostic that distinguishes competing causes.
Do not assume GNU and BSD output terminators behave the same or repeatedly adjust
an oracle to an unverified formatting assumption. Keep the independent byte oracle.
Read-only diagnosis does not renew a test attempt. Commit independently validated
fixes separately and save the unresolved proposal without leaving unvalidated
source edits active; preserve the owner's stop and unused full-run allowances.

## An advisory readiness rule must not become a permanent workflow gate

2026-11-10, Phase 2 closeout: the formal budget defines idle by load1 below half
the CPU count. An agent-added quarter-CPU threshold and blanket ban on observing
other build processes caused repeated handoffs without spending the still-authorized
measurement. That additional heuristic was not the budget contract. Reassess such
heuristics before asking the owner to coordinate routine execution.

Use the formal classification together with actual spare CPU measurements to choose
a suitable natural window, record conditions and retain the original time ceiling.
An observed process name does not by itself measure host contention. Existing build
parallelism can be selected explicitly within the approved cap; independently running
identity legs must retain their serial overrides. None of this renews a consumed
attempt, weakens a control, changes an explicit owner stop or permits fabricated load.

## Validate goal metadata before a final verification handoff

An already-executed Phase 2 used MVP mode with a legacy technical goal rather than
the current runtime's required user-story syntax. The verifier correctly refused
its preflight. Reconcile the existing goal's actor, capability and outcome without
changing the accepted scope or rerunning completed planning. Keep the same success
criteria and prove the canonical validator accepts the corrected wording. Check
this format during planning so the mismatch cannot become a late owner handoff.

## Name static refusal reasons plainly and scan rights before checker commits

2026-11-11, Phase 3 checker-rights false positive:

- Use `reason` for static refusal and control-result variables in shell checkers. The rights scan treats secret-like names such as `token` as sensitive even when a checker is storing a harmless expected refusal label; the name alone can turn an otherwise clean check into a false positive.
- When a checker shell assignment or refusal variable changes, run the attributable history scan (`checks/check-rights.sh --history`) before the immutable task commit. Keep the locked denylist and detector controls active. If an earlier committed blob contains the false-positive literal, bind any disposition to its exact blob hash, path, line and literal match; do not suppress the whole file or rewrite history.
- Verify the current checker and the history scan both pass after the narrow fix. This caught a recurring review problem before it was repeated in later checker edits.

## Preflight cheap consistency before bounded test work

2026-11-13, Phase 4 runtime follow-up:

- Before a long build, test or one-shot lane, run a cheap preflight that checks
  its source table, exact mutation sites, referenced cases and control setup.
  Make the expensive command run that preflight itself, so standalone use and
  the bounded run share the same guard. Keep the complete tests and controls;
  preflight only avoids spending build time on deterministic setup mistakes.
- The Phase 4 `core-mutants` row rebuilt unchanged test translation units for
  each of 14 mutations, all of which edit `c/core/*.inc`. A focused run took
  88 seconds before and 71 seconds after reusing those test objects inside one
  invocation. All 14 exact failing-case sets and the no-op survival control
  remained intact. The 17-second comparison is directional: host load changed
  between samples, so it is not a controlled full-lane result.
- Keep this reuse inside the command's private temporary directory and only
  when the mutation table and include checks prove the test sources do not
  depend on the edited files. Fall back to compiling each mutant's full test
  sources if that contract changes. Do not retain objects across invocations,
  candidates or worktrees.
- A preflight or focused row pass does not qualify the canonical required lane
  or renew its one-shot allowance. Recheck the measured critical path after a
  complete approved run; preserve all current row limits and mutant controls.
- Put a negative preflight control before fixture preparation too: a cold or
  stale fixture path may compile generators before the expensive test itself.
  Review the complete command order, then exercise the control with a fresh
  output directory.
- When a required row times out, run that row alone under recorded host load
  before changing it. A 32.21-second standalone rights-history pass at load
  12.79/18 CPUs narrowed the Phase 4 timeout investigation but did not prove its
  original in-lane cause or authorize another full run.
- Adjacent required checks can share a build only when the canonical inventory
  orders the producer after every fixture input, and the consumer verifies the
  producer's run and tree identity, passing row records, exact cache inputs and
  installed prefix before reuse. Keep standalone check commands self-contained
  and add negative controls for stale receipts and changed cache inputs.
- Keep disposable runner output inside the candidate snapshot. A link from the
  snapshot's `build/check` to a missing host path is dangling, and linking to an
  existing host path lets the canonical runner wipe caller-owned output. The
  synthetic control should seed an existing host output marker and prove it
  survives the snapshot's wipe/recreate sequence; checking only an absent host
  path misses both conditions.
- A one-shot lane attempt can be consumed before its first row by harness setup.
  Retain the setup log and consumption receipt, fix the narrow cause, then build
  a new exact candidate. Do not call a setup failure a retryable run or reuse
  its approval.

## Build identity fields from accepted observations

2026-11-13, Phase 4 S0 identity follow-up:

- An expected guest rejection can suppress normal report fields even when the
  rejection itself is the behavior under test. Do not derive identity values
  from that output. Use a separate successful replay that observes the target
  verdict, then validate exact expected fields before publishing the sidecar.
- A passing producer row does not guarantee its downstream identity artifact is
  complete. Add a cheap local consistency check at the artifact boundary so a
  missing observation fails there, before the full consumer-validation row.
- A batched Git history extractor can reduce process launches, but preserve raw
  blob bytes, scan order, existing findings and exact historical dispositions.
  Compare a focused run with the existing row timing, record host load, and do
  not project a standalone result onto the aggregate lane without a comparable
  measurement.

## Keep negative controls proportional to the planted failure

2026-11-13, Phase 4 ledger-control reduction:

- The ledger hash control now stages only the real `fixtures/l0/good.xkqr` row
  in a minimal temporary Git repo, flips one byte, and runs the real checker.
  It still requires exactly one `ledger.hash` finding and the runner's expected
  exit 1. This avoids rebuilding unrelated generated fixtures in the control.
- Keep the positive ledger check complete: it still validates all 19 rows and
  generates each generated-only row twice with its declared fixture ID and
  path, so multi-output generator mapping remains enforced.
- The positive check took 11.32s and the narrowed control took 0.35s. The
  earlier full-lane ledger row took 23s under different host conditions; treat
  the comparison as directional, not as aggregate lane savings. The one-run
  allowance remained consumed and no full lane ran.
- After checker changes, run syntax/inventory/Bash compatibility checks, the
  exact control, the full rights and ledger detector set, its planted-nothing
  control, and the historical rights scan before committing.

## Scratch evidence must be persisted in the repo (Phase 5)

2026-12-02: the first scratch adapter proof lived only in a session scratchpad and was lost before it was recorded. Write scratch drivers, authored adapter sources and result records into the repo as they are produced. Keep scratch-only material under `docs/` so the naming and rights checks still cover it, apply edits to a scratch clone by appending authored text rather than committing upstream hunks, and report a stream that cannot be reproduced through a candidate contract as a classified negative result instead of routing around the contract.

## Libretro observations begin at the frontend run boundary

2026-12-04, local RetroArch smoke:

- A frontend may install Libretro callbacks after `retro_load_game`; callback
  availability logged there is not a reliable signal. Inspect readiness on the
  first `retro_run` instead.
- Track controller transitions, video output and audio output independently.
  Here, two Start presses reached the core, video changed from partly nonblack
  to all-black while audio continued, and separate bounded runs produced
  all-black/silent output. These are exploratory observations, not proof of
  guest response, playability or compatibility.
- Use the source-built diagnostic's semantic assertions to establish guest
  progress. An input log proves delivery to the core, not that the game
  responded; a nonzero audio stream proves callback data, not listening
  fidelity. Keep local game content and identifying data out of shared records.

## Test ROMs should localize a demonstrated gap

2026-12-05, SNES diagnostic-corpus survey:

- There is no single established SNES test battery comparable to the
  cross-project examples. AccuracyCoin is for NES; Mooneye is for Game Boy.
  SNES coverage is split across CPU/APU instruction, PPU, DMA and controller
  cases, with different result protocols and evidence limits.
- Start with project-owned source-built fixtures and semantic assertions. Add
  only the smallest diagnostic pair that distinguishes a demonstrated failure;
  a large visual-only corpus can add maintenance without locating the fault.
- Treat license, exact upstream/source identity, tested hardware profile,
  machine-readable expected result and a negative control as per-ROM
  requirements. A repository license or matching hash alone is not blanket
  permission or accuracy evidence. See the
  [test-ROM strategy](../.planning/research/milestone-selection-2026-12/TEST-ROM-STRATEGY.md).

## Libretro frontend evidence must include a run

2026-12-06, Phase 17:

- A successful `retro_load_game`/`xkq:loaded` record proves the frontend attached
  content, not that it called `retro_run`. Keep first-run readiness as a
  separate predicate. If readiness is absent but the core log callback works,
  inspect the frontend's pause/menu/focus/unload path before changing core code.
- Record the exact effective frontend config and focus state. RetroArch can
  pause on focus loss when `pause_nonactive` is enabled; a candidate config is
  not evidence until the frontend actually loads it. Keep diagnostic configs
  windowed and use `pause_nonactive=false` when the intended check must keep
  running in the background.
- A scripted Libretro frontend such as Emutest is useful for exact input masks,
  guest assertions and captured framebuffer callbacks, with a wrong-input
  control. Its headless output cannot establish a GUI viewport or replace the
  named target frontend's integration evidence.
- A desktop frontend launched from a shell may lack access to the macOS display
  service even when it builds and loads the core. Verify GUI-session access
  before treating its callback or viewport path as tested.
- RetroArch BSV input is scoped to each frame; a missing button event reads as
  released. Repeat the required individual Joypad IDs on every replay frame and
  independently decode the file against the exact frontend version before
  launch. Keep version-specific header padding local to a one-off fixture.
- In the owner-run RetroArch smoke, the receipt counted markers in
  `retroarch.log` but the helper redirected stdout/stderr to a separate
  `console.log` and never searched it. The screenshot showed the guest's red
  `FAIL` frame, proving a run and visible video despite zero counted runtime
  markers. Do not treat a zero count from one sink as proof a callback never
  ran. Search every captured sink, keep raw logs in private task scratch until
  reviewed, and remove them after recording the sanitized result.

- This host's one-time interactive-Terminal RetroArch run succeeded, while
  direct and PTY agent launches and a null-driver CLI attempt exited 134 before
  core load. Do not ask the owner to repeat a bounded run to overcome the same
  tool boundary; use the retained result and automated headless/mock checks,
  and retry only after the launch environment materially changes.
- RetroArch saved the task-local config despite `config_save_on_exit=false`.
  Treat that option as a preference, not a safety boundary; isolate all write
  paths and confirm ordinary config remains untouched.

## Keep a rollback copy before replacing a user-local core

2026-12-07, personal RetroArch install:

- Replacing the installed Libretro module without retaining the prior binary
  made an exact rollback unavailable when the owner reported that an SNES
  title no longer launched. The current module's log showed a clean refusal
  because the Libretro adapter still selected the ROM-only cartridge profile;
  the local title requires the experimental battery SRAM route.
- Before another app-local core replacement, copy the exact existing module
  into task-owned private scratch and record size and SHA-256. Keep that copy
  until the app launch check passes. If it fails, restore the exact copy and
  verify its hash; do not substitute an unverified historical build. Do not
  preserve local ROM paths, hashes, saves, or media in shared artifacts.
