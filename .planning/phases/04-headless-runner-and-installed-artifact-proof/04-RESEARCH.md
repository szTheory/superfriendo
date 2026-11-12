# Phase 4: Headless Runner and Installed-Artifact Proof - Research

**Researched:** 2026-11-11
**Domain:** C17 headless runner, replay evidence, relocatable CMake package, cross-target determinism, CI and bounded runtime qualification
**Confidence:** HIGH for repository seams and recorded stops; MEDIUM for toolchain/CI recommendations pending owner gates

<user_constraints>
## User Constraints (from CONTEXT.md)

### Locked Decisions

#### Inherited scope and evidence
- D4-01: Retain the canonical C17/CMake machine, experimental xkq facade and
  source-built original S0 diagnostic. Reuse the real replay/installed-consumer
  implementation; do not create a second emulator or a parallel replay parser.
- D4-02: G4 confirms the exact bounded NTSC/LoROM/no-chip/no-SRAM/port-1 model.
  Retain model-not-qualified, no hardware/game/audio-accuracy claim, counted silent
  stereo, labelled APU-port shortcut and IPL not executed. New peripherals,
  geometry, full audio and a browser claim remain outside this phase.
- D4-03: Preserve semantic guest assertions separately from progress, video and
  audio hashes. A second-target match is a determinism control only. Silent S0
  cannot prove nonzero waveform production: research must distinguish testing
  the audio observer with original synthetic signal controls from machine audio
  implementation, and must not silently implement or qualify Phase 7 audio.
- D4-04: Package proof must use a genuinely moved install and a separately built
  consumer against that install, with artifact/source/fixture/profile identity.
  Version fields stay distinct and are added only for concrete consumer needs;
  no stable ABI or public release is authorized.

#### Runtime and resource stops
- D4-05: Preserve the measured 319.13s result above the 240s loaded ceiling;
  the owner deferred only its Phase 3 exit effect to Phase 4. Keep 150s idle /
  240s loaded numeric targets, every check/control, row timeouts, four jobs,
  fourteen semantic core mutants plus the none control and the full-run retry
  stop. No old Phase 2 or Phase 3 run allowance is renewed by planning.
- D4-06: Plan an explicit disposition of
  `.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md` before
  Phase 4 closes. Harness wall time and emulated throughput are separate metrics.
  Investigate attributable critical paths and duplicate work first. The prior
  829-blob batch comparison is a measured lead, not an approved production patch
  or proof that the entire overrun is recoverable. Do not add caches, workers,
  dependencies, host-readiness rules or thresholds to manufacture a pass.
- D4-07: During research and plan authoring/revision, use read-only source/environment
  inspections and current primary documentation; do not run builds, replay suites,
  full lanes, vectors, mutants, benchmarks or timing probes merely to prepare plans.
  This planning-period limit does not stop authorized routine Phase 4 local
  implementation, focused builds/tests, reviews, fixes and bounded retests under
  the original autonomous request and current Phase 4 go-ahead. Any new full-run
  or performance window still needs a concrete bounded proposal and actual owner
  decision; preserve the existing stop until then.

#### Authority gates
- D4-08: G5 hosting/visibility is unresolved; git has no remote. A private GitHub
  repository is the current recommendation to evaluate, not an accepted choice.
  The connected GitHub account is szTheory. Prepare reviewable CI configuration
  and exact repository/action scope before seeking any creation/upload authority.
  Do not create a remote/repository, push, publish or spend hosted CI resources
  merely from plan creation or routine local Phase 4 approval. Local planning and
  authorized local implementation may proceed while G5 is open.
- D4-09: Audit available compiler/linker/runtime tools before choosing the second
  executable target. Existing wasm object compilation is not executed replay.
  Prefer already installed tools; do not install a runtime/toolchain or treat the
  superseded Rust G1 choice as blanket acquisition authority. Missing tools or
  material dependency consequences need an informed concrete decision.
- D4-10: Work sequentially on main; use Codex and the resolved model/effort pairs.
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

### Deferred Ideas (OUT OF SCOPE)

Full SPC700/DSP waveform and protected IPL execution, browser support claims,
additional machine profiles, libfuturo adapter changes (Phase 5), playable content,
public distribution, license/name clearance and releases remain separate.
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| RUN-01 | Developer can run a headless runner on a content file and an input recording, and receive an exit code plus separately observable machine progress, raw video bytes and raw audio samples | Reuse strict file/recording parser and replay driver; install a thin runner and expose text progress plus distinct raw streams/files. Current consumer prints progress/digest observations but does not write raw video/audio files. [VERIFIED: consumer/replay.c:94-100, 106-115, 810-840] |
| RUN-03 | Replay checks assert semantic guest behavior (register/memory result, diagnostic report or game state) alongside frame and audio digests; digests alone are labelled repeatability observations | Existing S0 guest-report assertions run before final digest output; preserve that ordering and label. [VERIFIED: consumer/replay.c:783-840; checks/s0-replay.sh:391-404] |
| RUN-04 | Audio checks assert sample counts and signal properties sufficient to catch silent, missing, truncated or stuck audio | Existing observer supports sample/nonzero/sign-change/distinct-value checks and size/control paths. Add original synthetic signal controls at observer seam; these do not prove S0 generates a waveform. [VERIFIED: consumer/expect.c:115-145, 256-298; consumer/replay.c:526-576] |
| RUN-05 | Native and a second build target (for example wasm32-wasip1) replay the same recording to identical digests as a determinism control, without any browser claim [GATE: browser-claim for any browser claim] | Existing Wasm check compiles freestanding objects only. Wasmtime and Node exist locally, but wasm-ld and a WASI SDK/sysroot do not; executable cross-target replay needs a bounded G1 toolchain decision. [VERIFIED: checks/wasm-core-object.sh:87-125; read-only environment audit, 2026-11-11] |
| PKG-01 | Developer can build a relocatable installable package (library, header, runner, SHA-256 manifest) with no ABI-stability promise | Extend exported static-library/header install with runner and identity-bound SHA-256 manifest; use relative install destinations and exported target metadata. [VERIFIED: CMakeLists.txt:55-65; CITED: https://cmake.org/cmake/help/v4.3/command/install.html] |
| PKG-02 | An installed-artifact consumer, built from a relocated copy of the package, passes its checks under sanitizers, proving the installed artifact and not just the source tree | Reuse move (not copy), imported-library location assertion and separately compiled ASan/UBSan consumer; extend it to exercise installed runner and manifest. [VERIFIED: checks/build-relocate.sh:100-130; consumer/CMakeLists.txt:19-38] |
| PKG-03 | The API/ABI version, behavior revision, state format, save format, content identity and profile remain distinct identifiers, added only when a real consumer needs them | Extend current run identity carefully; do not treat existing run-identity format or profile ID as API/ABI or state/save version. [VERIFIED: docs/identifiers.tsv:14-22] |
| COR-08 | Core API ownership, failure behavior and lifecycle order are documented and tested, including small/null output buffers and failed load preserving the active session | Existing installed-header contract consumer covers buffer, refusal, allocation and lifecycle cases; keep tests attached to moved artifact and add failed-load preservation if not covered by existing case inventory. [VERIFIED: consumer/CMakeLists.txt:94-109] |
| FND-05 | CI runs the same canonical command for the required path, and each added CI job is justified by a distinct recurring failure class | Local canonical command is configured. G5 hosting/visibility remains open, so hosted config/run requires its own authority. [VERIFIED: .planning/config.json workflow.test_command; 04-CONTEXT.md D4-08] |
| FND-06 | Maintainer can read a CI run's measured critical path and record any low-risk wait/cost improvement without removing a distinct check | Local runner emits per-row durations and a SLOWEST line; CI artifact/log retention and post-run review note can carry the path without a second required-path build. [VERIFIED: scripts/check.sh:74-80, 189; docs/checks.md] |
| PRF-10 | A performance lane measures emulated throughput on identified equal workloads with output and profile held constant, and no optimization lands without a measured bottleneck | Keep throughput separate from harness wall time. Define same content/recording/profile/output workload and report work plus elapsed time; set no threshold before evidence. [VERIFIED: .planning/REQUIREMENTS.md PRF-10; pending runtime todo:20-34] |
</phase_requirements>

## Project Constraints (from AGENTS.md)

- Keep deterministic machine behavior separate from file/clock/device/presentation host work; design from the real headless runner and installed consumer. [VERIFIED: AGENTS.md:31-34]
- Keep one canonical machine implementation and small adapters; prefer a flat dependency tree and require concrete lifetime/platform/license/supply-chain value for a dependency. [VERIFIED: AGENTS.md:35-42]
- Use original or rights-cleared fixtures with source, identity and redistribution evidence; a hash proves identity, not permission. Exclude commercial ROMs, private saves, credentials and protected firmware from source and public CI. [VERIFIED: AGENTS.md:43-46]
- Scope claims to a tested profile and evidence. A passing suite, another emulator's output or repeatable hash alone is not a hardware-accuracy result. [VERIFIED: AGENTS.md:47-49]
- Keep the canonical local command aligned with required CI; preserve visible skipped/missing evidence and meaningful negative controls. Add CI jobs only for distinct recurring failure classes and inspect measured critical paths after runs. [VERIFIED: AGENTS.md:61-73]
- Do not optimize without equal-workload measurement or remove a distinct check to improve time. [VERIFIED: AGENTS.md:70-73]
- Preserve material authority gates and existing stops; do not silently accept a risk or lift a stop. [VERIFIED: AGENTS.md:79-83]
- For checker shell assignments use the name reason rather than token. Before committing checker shell-assignment changes, run checks/check-rights.sh --history and retain controls; historical false-positive dispositions must match exact blob hash, path, line and literal. [VERIFIED: AGENTS.md:85-93]
- Do not copy another emulator's timing facts, API layout, benchmark thresholds, license or blocker as if they apply here. [VERIFIED: AGENTS.md:95-98]

## Summary

Phase 4 should extend the existing consumer and relocation proof into one installed product path: a thin xkq-run host adapter uses the existing recording/expectation parser and xkq facade, emits progress and raw streams separately, and preserves guest-semantic assertions as the pass condition before repeatability digests. The installed prefix should contain the library, public header, runner and SHA-256 manifest. A fresh consumer built against a genuinely moved prefix should validate those installed bytes under sanitizers. [VERIFIED: consumer/CMakeLists.txt:19-38; checks/build-relocate.sh:100-130; docs/identifiers.tsv:7-8]

There are two material limits. S0 is deliberately a silent-audio model, so observer tests can prove that the checking path catches synthetic silent, constant/stuck, malformed, truncated and nonzero patterns, but cannot qualify machine waveform generation. RUN-04 must remain explicitly unresolved as a machine-audio requirement unless an observer-only interpretation is accepted or audio implementation moves into scope. Also, executable Wasm replay is not currently buildable with audited local tools: Wasmtime and Node are present, but wasm-ld and a WASI SDK/sysroot are missing. The existing Wasm object check is compile/import evidence only. [VERIFIED: profiles/s0-ntsc-lorom.profile:2-30; checks/wasm-core-object.sh:87-125; read-only environment audit, 2026-11-11]

The Phase 3 required-lane result remains 319.13 seconds against the loaded 240-second ceiling, with all 39 rows and controls passing. That leaves 79.13 seconds over. The measured 829-blob extraction comparison saved 11.766 seconds on that isolated operation; it is a lead, not a production patch and not enough to establish that the full overrun is recoverable. Keep 150-second idle and 240-second loaded targets, four jobs, row timeouts, every check/control, fourteen semantic mutants plus none, and the consumed full-run retry stop unchanged. [VERIFIED: .planning/debug/phase3-required-runtime.md:19-29, 44-64; build/evidence/phase03-reviewed-eadd786/budget-result.txt]

**Primary recommendation:** Plan one integrated runner/package/consumer proof by extending existing CMake, consumer, identity and inventory seams. Keep RUN-04 and RUN-05 visibly gated as described, preserve G5 for hosted CI, and require a concrete one-run qualification proposal and owner decision before any new full required-lane or throughput window.

## Architectural Responsibility Map

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|-------------|----------------|-----------|
| Recording/content file access, command-line errors and raw-output destinations | Host adapter / runner | Existing consumer parser | File and CLI behavior belongs outside the deterministic core; reuse the strict parser. |
| Machine state, progress, frame/audio buffers and guest report | Canonical C17 core/facade | Runner | The runner drives the same facade; it must not duplicate machine or replay logic. |
| Replay expectation evaluation and digest observations | Consumer/replay layer | Check inventory | Semantic assertions and hashes are observer duties, separate from machine implementation. |
| Package export, runner, manifest and relocation proof | CMake package/build layer | Consumer/check harness | Prove installed bytes from a moved prefix with an independent consumer build. |
| Native/second-target execution evidence | Build target and local runtime | Shared replay consumer | Same original content, recording, profile and observer semantics must be used on both targets. |
| Hosted canonical required path and critical-path record | CI workflow | Local canonical check runner | Hosted CI is blocked on G5; canonical command and distinct checks remain the evidence contract. |
| Emulated throughput | Separate performance lane | Replay workload identity | Measures machine throughput, not required-check harness wall time. |

## Standard Stack

### Core

| Component | Version / state | Purpose | Why this is the standard |
|-----------|-----------------|---------|--------------------------|
| C | C17 | Canonical machine/facade and runner adapter | The phase retains the current implementation. CMake requires C17 with extensions off. [VERIFIED: CMakeLists.txt:3-8] |
| CMake | Project minimum 3.25; local 4.4.3 | Static library export, runner install and moved-prefix consumer | The repository exports xkq and resolves it with find_package from a moved prefix. Keep the existing package mechanism. [VERIFIED: CMakeLists.txt:3-8, 55-65; consumer/CMakeLists.txt:3-19; environment audit, 2026-11-11] |
| Existing consumer parser and replay driver | In-repository C sources | Content/recording input, semantic assertions and observation | It already exercises the real facade. A second parser would create divergent input semantics. [VERIFIED: consumer/CMakeLists.txt:27-38] |
| Existing SHA-256 helper and run identity | Current identity format quoted below | Bind source/build/fixtures and output observations | Extend the current evidence rather than adding crypto dependency. Digests are identity/repeatability evidence, not authenticity. [VERIFIED: consumer/replay.c:84-100; docs/identifiers.tsv:14-17] |

The source records this exact build contract: “cmake_minimum_required(VERSION 3.25)”, “set(CMAKE_C_STANDARD 17)”, “set(CMAKE_C_STANDARD_REQUIRED ON)”, and “set(CMAKE_C_EXTENSIONS OFF)”. [VERIFIED: CMakeLists.txt:3-8]

### Supporting local tools

| Tool | Audited version / availability | Purpose | Planning consequence |
|------|-------------------------------|---------|----------------------|
| Apple clang | 21.0.0 through /usr/bin/cc and /usr/bin/gcc | Existing native compiler | Present; project CMake rejects non-Clang compilers. [VERIFIED: CMakeLists.txt:24-26; read-only environment audit, 2026-11-11] |
| Homebrew LLVM 21 | clang 21.1.8, llvm-nm, llvm-objdump and llvm-size at /opt/homebrew/opt/llvm@21/bin | Existing Wasm core-object check | Use exact directory selected by scripts/lib/purity.sh; PATH absence is not evidence of absence. wasm-ld was absent there. [VERIFIED: scripts/lib/purity.sh:16-21; read-only environment audit, 2026-11-11] |
| Wasmtime | 50.0.1 | Candidate local WASI/core-Wasm runtime | Already installed; no runtime acquisition is needed. It cannot link C or supply a missing WASI sysroot. [VERIFIED: read-only environment audit, 2026-11-11; CITED: https://docs.wasmtime.dev/cli-options.html] |
| Node.js | 26.10.0 with WebAssembly API | Existing supplemental object-import check; possible runtime only with a suitable linked module and host interface | Present, but current C runner performs file I/O. Node WebAssembly core APIs need host imports; Node WASI is experimental and not a security boundary. No standalone Node runner path is established. [VERIFIED: checks/wasm-core-object.sh:121-125; read-only environment audit, 2026-11-11; CITED: https://nodejs.org/learn/getting-started/nodejs-with-webassembly, https://nodejs.org/api/wasi.html] |
| GitHub CLI | 2.101.0 | Local tooling for future GitHub review/configuration | Installed; no remote is configured and hosted authority remains open. Do not infer login/repository/workflow authority from binary presence. [VERIFIED: read-only environment audit, 2026-11-11; 04-CONTEXT.md D4-08] |

**External packages:** None are recommended. No package legitimacy or registry installation audit applies. Keep the CMake/Bash/source toolchain; do not add a runtime/helper dependency to sidestep an open gate. [VERIFIED: implementation and dependency review, 2026-11-11]

### Alternatives considered

| Instead of | Candidate | Tradeoff / disposition |
|------------|-----------|------------------------|
| A second native implementation | Node host-side replay or a separately written parser | Do not use: it duplicates parsing/replay semantics and does not prove the installed C runner. Existing Node does not supply a linked C Wasm executable. [VERIFIED: consumer/CMakeLists.txt:27-38; CITED: https://nodejs.org/learn/getting-started/nodejs-with-webassembly] |
| Object-only Wasm check as cross-target replay | Existing checks/wasm-core-object.sh | Keep it as compile/import control, but it does not execute a recording or compare replay digests. [VERIFIED: checks/wasm-core-object.sh:87-125] |
| Installing a new toolchain immediately | WASI SDK / wasm-ld | Do not acquire during planning. If execution still needs wasm32-wasip1 replay, prepare a bounded G1 request naming compiler, linker, sysroot, exact use and licensing; Wasmtime itself is already available. [VERIFIED: read-only environment audit, 2026-11-11; CITED: https://lld.llvm.org/WebAssembly.html] |

## Architecture Patterns

### System flow

    content file + timestamped recording
                    |
                    v
          installed xkq-run CLI
          / strict existing parser \
                    |
                    v
            canonical xkq facade
                    |
          +---------+----------+
          |         |          |
      progress   raw video   raw audio
          |         |          |
          +---------+----------+
                    |
                    v
       semantic guest expectations
                    |
                    v
        labeled repeatability digests
                    |
                    v
         exit status + run identity

The same prefix is moved, then a consumer built from separate source resolves the exported xkq target under that prefix and checks installed bytes. The second target must feed the same recording through the same parser and guest assertions before comparing digests. [VERIFIED: consumer/CMakeLists.txt:19-38; checks/build-relocate.sh:104-130]

### Recommended project structure

Extend the existing seams rather than splitting parsing or machine behavior:

    consumer/
      replay.c             # existing replay driver; grow into shared run path
      recording.c          # existing strict recording parser
      expect.c             # existing semantic and stream assertion engine
      CMakeLists.txt       # separate consumer build against imported package
    CMakeLists.txt         # exported package, runner target and manifest inputs
    checks/
      build-relocate.sh    # existing moved install and sanitizer consumer proof
      inventory.tsv        # register every new positive and negative control
    scripts/
      lib/identity.sh      # existing source/build/fixture/output binding

The reserved binary identifier is recorded verbatim as “runner_binary runner_binary xkq-run headless runner (Phase 4) reserved”; the active consumer is “consumer_binary consumer_binary xkq-replay C test consumer that replays recordings from an installed prefix active”. Do not rename the consumer or use the runner name for another implementation. [VERIFIED: docs/identifiers.tsv:7-8]

### Pattern 1: Thin file-host adapter

**What:** Keep path opening, CLI parsing, output destinations and diagnostics in the runner host layer. Feed bounded file bytes into the existing recording/content path, then drive the existing facade. Keep machine core independent of file, clock and device access. [VERIFIED: AGENTS.md:31-34; consumer/CMakeLists.txt:27-38]

**Recommendation:** Emit human-readable progress and failures on text output; make raw video and audio separate explicit byte streams or files so diagnostics cannot corrupt binary payloads. Make refusal/failure exit nonzero and avoid publishing final digests when semantic expectations fail, matching existing replay convention. [VERIFIED: consumer/replay.c:94-100, 810-840; checks/s0-replay.sh:391-404]

### Pattern 2: Export, move, then build the consumer

**What:** Use CMake exported target metadata and relative install destinations. Move the prefix, assert the original is gone, inspect imported target location, build a new consumer against the moved prefix only, then run contract and replay/package checks under ASan/UBSan. [VERIFIED: CMakeLists.txt:55-65; checks/build-relocate.sh:104-130; CITED: https://cmake.org/cmake/help/v4.3/command/install.html, https://cmake.org/cmake/help/v3.27/manual/cmake-packages.7.html]

Current source install pattern, quoted exactly:

    install(TARGETS xkq EXPORT xkqTargets ARCHIVE DESTINATION lib)
    install(EXPORT xkqTargets NAMESPACE xkq:: FILE xkqConfig.cmake DESTINATION lib/cmake/xkq)
    install(FILES include/xkq/xkq.h DESTINATION include/xkq)

[VERIFIED: CMakeLists.txt:62-65]

Add the runner and manifest to the same exported/install proof. Validate the manifest covers installed bytes and that consumer library/header/runner resolution uses the moved prefix. A source-tree runner or copied prefix is not sufficient. [VERIFIED: checks/build-relocate.sh:104-121; .planning/REQUIREMENTS.md PKG-01/PKG-02]

### Pattern 3: Preserve semantic results, stream observations and identity

**What:** First assert guest-owned results and required progress/sample invariants, then print digests as repeatability observations. Keep raw bytes available to the consumer check and bind each run to source/build identity, content identity, recording, profile and output digests. [VERIFIED: consumer/replay.c:94-100, 783-840; scripts/lib/identity.sh]

The identifier ledger states: “identity_format identity_format xkq-run-identity-v1 format id of the run identity record active”; “s0_machine_profile_id s0_machine_profile_id s0-ntsc-lorom candidate machine profile consumed by the Phase 3 cartridge loader and guest runner active”; and “guest_report_format_id guest_report_format_id xkq-guest-report-v1 versioned guest-written report consumed by the installed diagnostic consumer active”. These are separate run/profile/report identifiers, not an API/ABI version or save-state format. [VERIFIED: docs/identifiers.tsv:17, 21-22]

### Pattern 4: Test the audio observer with original signal controls

**What:** Preserve S0's intentional counted silence. Separately feed the observer original synthetic buffers representing all-zero, nonzero alternating, constant nonzero, missing, truncated and mismatched-count cases. Require the observer to detect each intended condition. Label this as observer/control evidence, never machine-generated audio. [VERIFIED: profiles/s0-ntsc-lorom.profile:29-30; consumer/expect.c:256-298; consumer/replay.c:526-576]

The profile values are “ipl_source=not-executed;later-gate” and “apu_shortcut=labelled-silence;port-shortcut;no-audio-claim”. The observer can assert S0's known silence and rational sample totals; this cannot meet RUN-04 as a claim that S0 detects a broken waveform generator because S0 does not generate a waveform. The plan must surface this requirement conflict and leave machine audio outside scope. [VERIFIED: profiles/s0-ntsc-lorom.profile:29-30; 04-CONTEXT.md D4-02/D4-03]

### Pattern 5: Keep the cross-target gate honest

Use the already installed Wasmtime runtime only after a real executable target exists. The existing LLVM check compiles each core source with --target=wasm32, then uses llvm-nm and optionally Node to inspect object imports; it does not link a runner, read a recording or compare replay digests. A future executable must use identical content, recording, profile, parser, semantic expectations and observation format on native and the second target. Compare digests only after both semantic checks pass. LLVM's linker documentation describes linking WebAssembly objects into a module. [VERIFIED: checks/wasm-core-object.sh:87-125; CITED: https://lld.llvm.org/WebAssembly.html, https://docs.wasmtime.dev/cli-options.html]

No audited installed path provides the missing wasm-ld/WASI sysroot. Keep acquisition as an explicit G1 gate; do not route around it with an unreviewed second host parser. There is no browser claim. [VERIFIED: read-only environment audit, 2026-11-11; 04-CONTEXT.md D4-09]

### Pattern 6: Separate required-lane runtime from emulated throughput

The required lane measures validation-harness wall time. PRF-10 should measure the same identified content, recording, profile and output mode with machine progress/work recorded, and report throughput separately. Keep the performance run out of the required lane unless it proves a distinct recurring failure class. Do not derive a pass threshold from the failed 319.13-second harness run. [VERIFIED: pending runtime todo:20-34; AGENTS.md:70-73]

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Recording validation | A runner-local or JavaScript parser | consumer/recording.c and consumer/expect.c | A second parser can accept different input and split the evidence path. |
| Machine execution | A parallel replay model or target-specific emulator | Existing xkq facade and same recording path | Cross-target equality is meaningful only when workload semantics remain the same. |
| SHA-256 | New crypto code or package | Existing consumer/sha256.c and vector check | The current helper is tested; a digest is identity evidence, not authenticity or signature. |
| Relocation test | Copying an install directory or testing source paths | Existing move-and-consume script extended for runner/manifest | Existing script proves relocation by moving p1 and checking imported location under moved prefix. |
| Check inventory and time reporting | Ad hoc workflow-only steps or a hidden second suite | scripts/check.sh, checks/inventory.tsv and existing row controls | Required checks and failures must remain visible and reconciled. |
| Emulator correctness from digests | Treating matching hashes as semantic or hardware proof | Existing guest report/assertion path plus separate raw observations | A digest establishes repeatability for a workload, not correctness or hardware accuracy. |

**Key insight:** Extend one source/consumer/evidence chain. Duplicating parser, execution, identity or build logic weakens the proof this phase is meant to establish. [VERIFIED: AGENTS.md:31-49; consumer/CMakeLists.txt:27-38]

## Common Pitfalls

### Pitfall 1: Calling a relocatable library a relocatable runner package

**What goes wrong:** Current CMake installs the static library, export file and public header. The runner is reserved but not installed; the consumer build creates xkq-replay from consumer source and copies SHA vectors beside the executable. [VERIFIED: CMakeLists.txt:62-65; consumer/CMakeLists.txt:27-38; docs/identifiers.tsv:8]

**How to avoid:** Install the runner and SHA-256 manifest, then invoke the installed runner from the moved prefix and build the test consumer separately against that prefix. Preserve vector lookup or pass an explicit installed vector path.

### Pitfall 2: Reporting only hashes or progress summaries

**What goes wrong:** Current replay prints progress fields and labeled digest observations, but RUN-01 additionally requires separately observable raw video bytes and raw audio samples. [VERIFIED: consumer/replay.c:810-840; .planning/REQUIREMENTS.md RUN-01]

**How to avoid:** Make raw stream outputs independently consumable and hash the exact same bytes. Keep human diagnostics off binary channels. Require guest-semantic expectations before publishing success digests.

### Pitfall 3: Turning a silent model into an accidental audio claim

**What goes wrong:** S0's profile deliberately labels silence and the APU-port shortcut. Requiring nonzero audio from the S0 machine would silently widen the model into Phase 7 audio. [VERIFIED: profiles/s0-ntsc-lorom.profile:29-30; 04-CONTEXT.md D4-02/D4-03]

**How to avoid:** Test observer properties with original synthetic buffers, keep S0 machine output count/silence assertions, and record RUN-04 machine-waveform coverage as unresolved rather than claiming it passed.

### Pitfall 4: Treating wasm object compilation as target execution

**What goes wrong:** The current check compiles separate C objects and inspects undefined imports. It does not link a runner, read a recording or compare replay digests. [VERIFIED: checks/wasm-core-object.sh:87-125]

**How to avoid:** Require a linked executable and same-recording replay evidence. If the missing linker/sysroot requires acquisition, stop at the G1 gate until an informed decision is recorded.

### Pitfall 5: Mutating the Phase 3 budget to obtain green output

**What goes wrong:** The recorded lane result is over budget even though checks passed; increasing ceilings, dropping controls, retries, added workers or host-readiness rules would alter the stop rather than resolve the measured path. [VERIFIED: .planning/debug/phase3-required-runtime.md:19-29, 44-64; pending runtime todo:15-34]

**How to avoid:** Keep targets and every control unchanged. Investigate attributable setup and duplicate work first; use equal-workload measurements before a production optimization.

### Pitfall 6: Overstating the batch-extraction lead

The source records: “Same829 blobs produced byte-identical output with11.977s individual versus0.212s batch extraction.” It also says per-blob subprocess overhead is confirmed removable setup cost, while the comparison was not the failed lane at identical host load. The measured saving is 11.766 seconds, less than the 79.13-second overrun; it cannot alone establish a recovery. [VERIFIED: .planning/debug/phase3-required-runtime.md:23-31, 57-64]

**How to avoid:** Treat batching as a narrowly measured candidate for future review only. Preserve detector bytes, exact path/line/literal identity and negative controls. Do not add Python or a cache from the prototype.

### Pitfall 7: Treating local GitHub CLI availability as hosted authority

**What goes wrong:** Git has no remote and G5 hosting/visibility is unresolved; the private repository is a recommendation only. [VERIFIED: 04-CONTEXT.md D4-08]

**How to avoid:** Prepare exact workflow config/action scope for review; do not create a repository, push or spend hosted CI resources before G5. Keep local canonical verification aligned.

## Runtime Disposition and Bounded Execution Proposal

**Current evidence:** Phase 3's clean candidate passed 39 of 39 required rows and controls but ran 319.13 seconds under load 51 with an 18-CPU host, against the 240-second loaded limit. The 150-second idle and 240-second loaded targets remain. The pending runtime todo explicitly says no extra full-run window was granted. [VERIFIED: .planning/debug/phase3-required-runtime.md:44-47; .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md:15-18]

**Measured remedy lead:** The 829-blob isolated comparison reduced extraction from 11.977 seconds to 0.212 seconds, saving 11.766 seconds. The mutant row measured 56 seconds including all fourteen mutants and none; even deleting that whole row would not cover 79.13 seconds and is disallowed. Exact decomposition of the failed total remains inconclusive. No production patch has been approved. [VERIFIED: .planning/debug/phase3-required-runtime.md:23-31, 57-69]

The reviewed lane's largest row durations were “core-mutants 56”, “check-rights 44”, “check-ledger 25”, “core-tests 18” and “checker-selftest 17” seconds. Preserve each row and its controls. The one directly measured low-impact lead is to reduce repeated Git process setup in the history portion of check-rights: the current source asks for a per-blob Git extraction and then scans the historical bytes; the isolated comparison used a binary-safe batch reader and compared all 829 outputs byte-for-byte. If considered during implementation, retain exact bytes and manifest/detector semantics, avoid introducing Python, and independently verify detector controls and the full history scan. The sampled saving covers only 11.766 of the 79.13-second overrun. No comparable evidence establishes a safe reduction in check-ledger, core-tests or checker-selftest. [VERIFIED: build/evidence/phase03-reviewed-eadd786/timing.txt:1-17; checks/check-rights.sh:187-204; .planning/debug/phase3-required-runtime.md:57-69]

**Plan for the todo:** Before Phase 4 closes, explicitly disposition .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md: close it with preserved over-budget evidence and accepted follow-up, or keep it pending with a named owner/action. Do not mark the lane qualified on the evidence currently available. [VERIFIED: pending runtime todo:20-34]

**Any later full required-lane request should be a single bounded proposal prepared at execution, not performed during planning.** It should identify:

1. Exact clean source commit/tree and identities for original content, recording, S0 profile and output mode.
2. Target conditions and evidence capture for idle versus loaded execution; retain fixed 150-second and 240-second ceilings.
3. Unchanged canonical required command, full check/control inventory, row timeouts, four-job limit, and fourteen semantic mutants plus none control.
4. Log location and a same-log measured critical-path record.
5. One full run only after an explicit new window decision; stop on failure, with no retry, unrelated process stop, new readiness rule or ceiling change.

The prior Phase 2/3 run allowance is consumed. A bounded proposal does not renew it. A separate throughput measurement needs its own concrete workload and bounded execution decision; it cannot be used to claim the required lane meets its wall-time target. [VERIFIED: 04-CONTEXT.md D4-05/D4-07; pending runtime todo:20-34]

## State of the Art

| Older/incomplete evidence | Phase 4 evidence target | Impact |
|---------------------------|-------------------------|--------|
| Exported library/header plus moved-prefix consumer | Moved package includes library, header, runner and manifest; separately built consumer exercises installed artifacts | Proves the claimed installed runner package, not just a library import. [VERIFIED: CMakeLists.txt:62-65; REQUIREMENTS.md PKG-01/PKG-02] |
| Freestanding Wasm object/import check | A linked target replays the same input and compares output digests after semantic assertions | Object checks remain useful but are a different evidence rung. [VERIFIED: checks/wasm-core-object.sh:87-125] |
| S0 count/silence contract | Observer controls exercise signal properties on original synthetic buffers; Phase 7 owns machine waveform behavior | Avoids converting observer correctness into an audio implementation claim. [VERIFIED: profiles/s0-ntsc-lorom.profile:29-30; 04-CONTEXT.md D4-03] |
| Existing aggregate lane duration and SLOWEST line | Preserve row logs and write a critical-path disposition after each authorized CI/full-lane run | Keeps FND-06 useful without removing a distinct check. [VERIFIED: scripts/check.sh:74-80, 189; AGENTS.md:70-73] |

**Current documentation checked:** CMake install/export and relocatable package documentation; LLVM lld WebAssembly link model; Node WebAssembly/WASI docs; Wasmtime CLI; GitHub workflow syntax/artifact/security docs; OWASP ASVS 5.0.0. Links and scope notes are in Sources. [CITED: https://cmake.org/cmake/help/v4.3/command/install.html; https://lld.llvm.org/WebAssembly.html; https://nodejs.org/api/wasi.html; https://docs.wasmtime.dev/cli-options.html; https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax; https://github.com/OWASP/ASVS]

## Assumptions Log

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| — | No unresolved training-only technical claim is used as an implementation requirement; target acquisition and RUN-04 acceptance remain open decisions instead of assumptions. | — | Planner should preserve the listed gates and not treat an unverified alternative as owner-approved. |

## Open Questions

1. **RUN-04 scope:** Can Phase 4 satisfy RUN-04 with synthetic observer controls while preserving silent S0, or must the requirement remain open until Phase 7 audio?
   - What we know: The profile explicitly labels silent output and no audio claim; expectation code can measure nonzero, sample count and sign changes. [VERIFIED: profiles/s0-ntsc-lorom.profile:29-30; consumer/expect.c:115-145, 256-298]
   - What's unclear: Whether “catch silent” means detecting a regression in a machine expected to emit nonzero samples, which this profile cannot do.
   - Recommendation: Plan observer controls and explicit unresolved status; do not implement DSP/SPC700 audio to close the wording gap.
   - **RESOLVED (planning disposition only):** Routed to the existing blocking owner checkpoint in 04-04-PLAN.md Task 3. The actual RUN-04 interpretation remains **PENDING**; no owner reply has been received, no machine waveform coverage is accepted, and observer evidence cannot close the requirement by itself.
2. **G1 executable second target:** Is acquisition of a WASI compiler/linker/sysroot approved if execution still requires wasm32-wasip1 replay?
   - What we know: Wasmtime and Node are installed; wasm-ld and WASI SDK/sysroot were not found in audited locations. Existing wasm objects are not executable replay. [VERIFIED: read-only environment audit, 2026-11-11; checks/wasm-core-object.sh:87-125]
   - What's unclear: Owner decision on installing the precise needed compiler/linker/sysroot.
   - Recommendation: Keep a bounded G1 checkpoint; do not install or substitute an unproven Node host architecture.
   - **RESOLVED (planning disposition only):** Routed to the existing exact-acquisition blocking owner checkpoint in 04-05-PLAN.md Task 2, before Task 3 can acquire anything. The actual G1 decision remains **PENDING**; the concrete pinned proposal confers no download or installation authority.
3. **G5 hosted CI:** Which repository visibility and exact GitHub workflow/action scope is approved?
   - What we know: No remote is configured; private GitHub is a recommendation only. [VERIFIED: 04-CONTEXT.md D4-08]
   - What's unclear: Hosting/visibility and permission to create/upload/run.
   - Recommendation: Prepare reviewable local workflow configuration, but keep FND-05/06 hosted evidence gated until that decision.
   - **RESOLVED (planning disposition only):** Routed to the existing G5 blocking owner checkpoint in 04-07-PLAN.md Task 2, before the hosted actions in 04-10-PLAN.md. The actual hosting/visibility/upload/resource decision remains **PENDING**; local configuration is not hosted evidence or external-write authority.
4. **Required-lane qualification:** What exact one-run window is authorized after the implementer supplies the bounded proposal?
   - What we know: 319.13s remains over 240s, and prior retry authority was consumed. [VERIFIED: .planning/debug/phase3-required-runtime.md:44-48; pending runtime todo:15-18]
   - What's unclear: No new full-run window is currently authorized.
   - Recommendation: Preserve the stop now. At execution, present exact commit/workload/profile/output/host conditions and unchanged controls, then await the actual window decision.
   - **RESOLVED (planning disposition only):** Routed to the existing independently bounded runtime-window blocking owner checkpoint in 04-08-PLAN.md Task 2, before the measurements in 04-09-PLAN.md or any hosted run. Actual local/throughput/hosted window decisions remain **PENDING**; the consumed full-run stop and failed 319.13s/240s verdict remain unchanged.

## Environment Availability

Read-only availability/version audit performed 2026-11-11. No build, replay, test, compile probe, installation, benchmark or runtime experiment was run for this research. [VERIFIED: research session audit]

| Dependency | Required by | Available | Version / location | Fallback |
|------------|-------------|-----------|--------------------|----------|
| CMake | Native package and moved consumer | Yes | 4.4.3; project minimum is 3.25 | None needed for local planning |
| Native C compiler | Current library, runner and consumer | Yes | Apple clang 21.0.0 via /usr/bin/cc and /usr/bin/gcc | Project CMake rejects non-Clang |
| Homebrew LLVM | Existing Wasm core-object check | Yes | /opt/homebrew/opt/llvm@21/bin; clang 21.1.8, llvm-nm, llvm-size, llvm-objdump | Use exact path selected by scripts/lib/purity.sh |
| wasm-ld | Link second target executable | No | Not found in project-selected LLVM 21 path | G1 acquisition gate; no speculative linker substitute |
| WASI SDK/sysroot | Compile/link C file-I/O runner for wasm32-wasip1 | No | Checked common Homebrew and /usr/local locations; absent | G1 acquisition gate; do not add Node host replay parser |
| Wasmtime | Execute a linked WASI module | Yes | 50.0.1 | Already available; does not replace linker/sysroot |
| Node.js WebAssembly | Existing object-import supplement | Yes | Node 26.10.0 | Object inspection only; no current runner executable |
| GitHub CLI | Local GitHub config work | Yes | 2.101.0 | No configured remote; G5 still blocks hosted actions |
| Git remote | Hosted repository/CI target | No | git remote -v returned no entries | Resolve G5 before any create/push/hosted run |

**Missing dependencies with no current fallback:** wasm linker and WASI C sysroot/compiler, if RUN-05 requires executable C Wasm replay. This is a bounded owner decision, not a planning-time acquisition task.

## Validation Architecture

Nyquist validation is enabled. The configured canonical command is “/bin/bash scripts/check.sh --lane required --require-clean”. It was inspected but not run because the context explicitly prohibits it and preserves the exhausted run stop. [VERIFIED: .planning/config.json workflow.nyquist_validation and workflow.test_command; 04-CONTEXT.md D4-07]

### Test framework

| Property | Value |
|----------|-------|
| Framework | Existing Bash inventory runner, CMake/CTest consumers, C17 checks |
| Config file | checks/inventory.tsv and checks/tests.expected |
| Canonical required command | /bin/bash scripts/check.sh --lane required --require-clean |
| Quick Phase 4 command | No independently established sub-30-second command covers these new end-to-end requirements. Add focused inventory rows for the controls; use the canonical command only within an authorized execution window. |
| Full suite command | /bin/bash scripts/check.sh --lane required --require-clean |

### Phase requirements to validation map

| Req ID | Behavior to verify | Test type | Automated command | Existing coverage |
|--------|--------------------|-----------|-------------------|-------------------|
| RUN-01 | File + recording CLI, exit code, independently consumable progress, raw video and raw audio | Consumer integration | Register a runner row in checks/inventory.tsv invoking installed xkq-run with original fixture/recording | Partial: consumer reports summaries, not raw output files |
| RUN-03 | Guest semantic assertion passes before frame/audio digest and repeatability label | Replay regression + wrong-expectation control | Extend checks/s0-replay.sh, keeping positive semantic assertions and wrong-expectation control | Partial: semantic report and digests exist |
| RUN-04 | Observer detects silent, nonzero, constant/stuck, missing, truncated and wrong-count synthetic controls; S0 machine stays explicitly silent | Observer unit/integration | Add original synthetic buffers and expected-failure controls; register them | Partial: count/format/truncation and silent expectations; no independent nonzero waveform source |
| RUN-05 | Native and executable second target consume identical content/recording/profile and match digests after semantic assertions | Cross-target integration | Add executable replay inventory row gated on G1 toolchain; keep object-import check distinct | Missing: only Wasm object compile/import exists |
| PKG-01 | Install library/header/runner/manifest and relocate without source/build absolute references | Package smoke | Extend checks/build-relocate.sh and inventory | Partial: library/header export and relocation exist |
| PKG-02 | Separate consumer and runner use moved installed bytes under sanitizers | Installed-artifact integration | Extend sanitizer build-relocate check; assert imported/runner paths resolve under moved prefix | Partial: consumer/library contract under ASan/UBSan |
| PKG-03 | Identity fields remain distinct and only consumer-needed fields are present | Identity schema/control | Extend scripts/lib/identity.sh validation and inventory with source/artifact/fixture/profile | Partial: run/build/fixture and profile identities exist |
| COR-08 | Small/null buffers, lifecycle and failed-load preservation through installed API | Contract integration | Extend installed consumer contract inventory only for uncovered failed-load preservation | Partial: many contract refusal/buffer/lifecycle cases exist |
| FND-05 | Hosted CI invokes same canonical required command with justified jobs | Hosted configuration / manual authority gate | Review workflow config; actual hosted command requires G5 | Missing: no remote; hosting open |
| FND-06 | CI records row timing/slowest path and reviewable low-risk disposition | CI artifact + process record | Preserve scripts/check.sh timings; retain result log; add documented review note | Partial locally: SLOWEST and per-row timing are emitted |
| PRF-10 | Equal identified workload throughput measurement with output/profile fixed | Separate performance experiment | Separate bounded performance command/lane after explicit execution window | Missing: no executable throughput lane identified |

**Wave 0 gaps:** Runner raw-output contract and controls; installed runner and manifest; relocated consumer checks for those bytes; isolated synthetic audio-observer controls; executable second-target toolchain gate; CI action scope/G5; a separately bounded throughput workload; and a disposition record for the pending runtime todo. These are planning gaps; no test/build action was performed here.

## Security Domain

Security enforcement is enabled at ASVS level 1. This is a local C CLI/package path with file input/output and GitHub workflow configuration; it is not an HTTP service. [VERIFIED: .planning/config.json security_enforcement/security_asvs_level; consumer/replay.c:106-115]

OWASP ASVS 5.0.0 names V2 “Validation and Business Logic”, V5 “File Handling”, and V11 “Cryptography”. Use those categories for this phase. [CITED: https://github.com/OWASP/ASVS; https://github.com/OWASP/ASVS/blob/master/5.0/en/0x11-V2-Validation-and-Business-Logic.md; https://github.com/OWASP/ASVS/blob/master/5.0/en/0x14-V5-File-Handling.md; https://github.com/OWASP/ASVS/blob/master/5.0/en/0x1A-V11-Cryptography.md]

| ASVS category | Applies | Standard control |
|---------------|---------|------------------|
| V2 Validation and Business Logic | Yes | Strict bounded recording/expectation parsing, reject malformed content/arguments, preserve active session on failure. |
| V5 File Handling | Yes | Bound input sizes; keep raw destinations explicit; fail closed on unreadable inputs or write failure; avoid partial-success digests. |
| V11 Cryptography | Yes | Reuse SHA-256 implementation and identity checks. Hashes are not signatures or permission proof. |
| V6 Authentication | No local user/session authentication | No authentication feature is in scope. |
| V7 Session Management | No web session | Not applicable to this local runner. |
| V8 Authorization | No application roles | Not applicable to this local runner. |
| V4 API and Web Service | No network API | The C facade is local library API, not an HTTP service. |

For a future Wasmtime invocation, preopen only the fixture/input and output directories needed by the run; do not make broad workspace access a default. Wasmtime supports explicit preopened directories. [CITED: https://docs.wasmtime.dev/cli-options.html]

## Sources

### Primary repository evidence

- AGENTS.md - engineering, rights, claims, CI and checker constraints; read directly.
- .planning/phases/04-headless-runner-and-installed-artifact-proof/04-CONTEXT.md - locked choices, discretion and deferred scope; read directly and copied above.
- .planning/config.json, .planning/REQUIREMENTS.md, .planning/ROADMAP.md - workflow, requirement IDs, phase goal and gates.
- consumer/replay.c, consumer/recording.c, consumer/expect.c, consumer/CMakeLists.txt, CMakeLists.txt - replay/parser/expectation and package seams.
- checks/build-relocate.sh, checks/wasm-core-object.sh, scripts/lib/purity.sh, scripts/lib/identity.sh - relocation, object-only target, tool path and identity evidence.
- profiles/s0-ntsc-lorom.profile, docs/identifiers.tsv, fixtures/LEDGER.tsv, docs/decisions/G4-first-profile.md - exact profile, identifiers, original fixture and authority boundaries.
- .planning/phases/03-s0-vertical-slice/03-VERIFICATION.md, 03-CLOSEOUT.md, 03-PREAPPROVAL-RUNTIME.md, .planning/debug/phase3-required-runtime.md, .planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md, docs/decisions/phase3-runtime-gate-proposal.md - Phase 3 evidence and unrenewed runtime stop.

### Official technical documentation

- [CMake install() command](https://cmake.org/cmake/help/v4.3/command/install.html) - install/export commands and destination behavior; checked 2026-11-11. [CITED]
- [CMake packages manual](https://cmake.org/cmake/help/v3.27/manual/cmake-packages.7.html) - relocatable exported package guidance; checked 2026-11-11. [CITED]
- [LLVM lld WebAssembly](https://lld.llvm.org/WebAssembly.html) - linking Wasm objects into a module; checked 2026-11-11. [CITED]
- [Node.js with WebAssembly](https://nodejs.org/learn/getting-started/nodejs-with-webassembly) and [Node.js WASI API](https://nodejs.org/api/wasi.html) - host imports, file access and experimental WASI status; checked 2026-11-11. [CITED]
- [Wasmtime CLI options](https://docs.wasmtime.dev/cli-options.html) - running modules and explicit preopened directories; checked 2026-11-11. [CITED]
- [GitHub Actions workflow syntax](https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax), [workflow artifacts](https://docs.github.com/en/actions/concepts/workflows-and-actions/workflow-artifacts), and [secure use reference](https://docs.github.com/en/actions/security-for-github-actions/security-guides/security-hardening-for-github-actions) - workflow permissions, artifacts and action pinning; checked 2026-11-11. [CITED]
- [OWASP ASVS](https://github.com/OWASP/ASVS) - 5.0.0 category names and relevant V2/V5/V11 control sections; checked 2026-11-11. [CITED]

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - sourced from active CMake/consumer implementation and read-only local tool versions.
- Architecture: HIGH - existing boundaries and relocation path were inspected directly; runner/raw outputs are gaps, not claimed implemented.
- Pitfalls: HIGH for profile/runtime/source constraints; MEDIUM for toolchain and CI details based on official docs and local audit.

**Research date:** 2026-11-11
**Valid until:** 2026-12-11 for stable source architecture; re-audit local tool versions and official docs before execution or any G1/G5 decision.
