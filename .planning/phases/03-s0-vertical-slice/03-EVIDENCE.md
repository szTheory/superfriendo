# Phase 3 S0 diagnostic evidence packet

## Decision boundary

This packet supports only the original source-built S0 diagnostic on the
`s0-ntsc-lorom` software-model candidate. The claim is rung L0 and uses the
shared `diagnostic-only` claim profile. Passing checks establish the named
program/model behavior and bind it to current-run inputs. They do not establish
console timing or hardware compatibility. `owner_confirmed=G4:2026-11-11`,
`profile_scoped_claims=none`, and G4 was pending when this packet was prepared.
The owner has since confirmed this exact candidate; the dated reply and final
profile hash are recorded in `docs/decisions/G4-first-profile.md` below.
Confirmation leaves `profile_scoped_claims=none` and
`hardware_revision=model-not-qualified`; it does not qualify hardware behavior.

The tested candidate assumes NTSC timing, 1364 master clocks per line and 262
lines per nominal field (357,368 clocks), non-interlace and 224 visible lines;
LoROM, no enhancement chip, no SRAM, and one standard controller on port 1.
The hardware revision remains `model-not-qualified`. The manual supplies only
approximate controller-read timing and does not establish exact event priority,
snapshot point or recurrence. The oscillator rates, beam geometry, silent sample
ratio, initial sample epoch and reset phase mapping below remain model
assumptions where the source does not define them.

## Current-run identity and execution

**Post-review status:** source fixes `b6f3dfc`/`e7f627d` passed independent
source, focused-control, coverage and security-delta review. The exact reviewed
candidate clean required run passed all39rows/controls at eadd786, but the
319.13s aggregate runtime exceeds the unchanged loaded240s ceiling. The bcc1ad9
run below is historical pre-review evidence. No timing compliance or G4 readiness
is inferred from the current correctness pass. See
`03-REVIEW-CLOSEOUT.md`, `03-VALIDATION-AUDIT.md` and `03-SECURITY.md`.


The required lane writes `build/check/run-identity.txt` and
`build/check/work/s0-run-evidence.tsv`. The identity record binds the clean
source-tree digest, profile, inventory, fixture ledger, generated source-built
images, recording, installed artifacts, separate progress/video/audio streams,
claim hash and exact check results. The S0 sidecar adds the generator/spec/
wrapper/report-schema hashes; PASS, FAIL and refusal image hashes; recording and
content hashes, seed, profile, time unit and end; guest verdicts; selected
timing/profile fields; and the exact executed cases, assertions and controls.
The final validator compares the sidecar to the same run id, source tree,
manifest, row logs, profile and artifacts. The wrapper control row contributes
its own log hash and exact sets. Any inventory containing an S0 row must contain
the full S0 row group and manifest; a partial inventory is rejected. Only a
mini inventory with no S0 rows takes the no-S0 path.

The clean required run's exact id, source-tree prefix, row/control totals,
`CHECK RESULT`, runtime and budget verdict are recorded in
`03-14-SUMMARY.md`. The same measured log is
`build/lane-budget/03-14.log`; budget parsing reads that log and does not rerun
the lane. A dirty integration run is useful debugging feedback but is not
citable milestone evidence.

The pre-review clean gate was run against commit `bcc1ad94162d842864edf9fabf2bb8a7b90deea3`
with source tree
`1a015d952596bba6b4f4cc2024d117831fe9da858b73d1217a2302433f01a67d`. Run
`20261111T201229Z-22199` recorded `worktree=clean`, 39/39 required rows, 39/39
controls and `CHECK RESULT: PASS`. The S0 replay log recorded 95 assertion
records, 17 cases and 15 default controls; the independent control-row log
recorded 17 assertions and 8 controls. The identity record stores sidecar hash
`49ca6b6ba9f593308d363e7dac3e901808c00a0d117d8f43bf3bb72e6357f2ce`, control
row log hash `10e3526d4ca3ca0072132cd20eb35d6a579823e1da6bf7ac7a83ec2b839e7e59`,
and the separate progress, raw-video and silent-audio digests listed below.
The recorded diagnostic claim is rung L0, profile `diagnostic-only`,
`worktree=clean`; the identity record still says no hardware profile is
confirmed (`owner_confirmed=no`, `profile_scoped_claims=none`).

The measured run took 228.03 seconds. The same-log budget parser classified it
as loaded (load average 27.57, 18 CPUs) and returned `verdict=ok` against the
unchanged 240-second loaded ceiling; the idle ceiling remains 150 seconds. The
slowest rows were core-mutants 38s, check-rights 29s, core-tests 19s,
check-ledger 16s and core-purity-mutations 13s. No duplicate project build or
leftover project worker was found to remove. An earlier clean attempt failed
before this fix at 270.89 seconds and has been preserved separately under
`build/lane-budget/03-14-initial-run/`; its history/control failures are recorded
as resolved in the Summary.

Pre-review clean-run stream digests are progress
`7ed1e2dd95b1169fb8fdf7424782f3e98a4426189f194b2582040354f387561d`, video
`68025e15f39a2ad5698a7500b6f2e3b48d46aeb5a30923993d9eddb578e14170`, and audio
`30d0613e5bfb4a1ce1848ccb1a17c52af1d9b3f0a7ee00544cdb403a327dbf7c`. They are
repeatability identifiers for this run, not accuracy claims.

## Guest result, loader and raw video

`s0-source` builds the original readable diagnostic and PASS/FAIL/refusal
images, checks their fixture ledger and parses the LoROM envelope. The installed
`s0-replay` path reads the guest's report from WRAM and asserts the guest verdict
independently from output hashes. Its positive run checks a real PASS report;
the guest-failure case checks the distinct failure report. The run binds both
generated images and their semantic results to the current source and fixture
identity.

The diagnostic copies raw 256×224 frame bytes through the public installed
consumer. Independent pixel assertions identify the PASS glyph/background and
the distinct FAIL glyph/background. Frame dimensions, counts, metadata and
timing are checked separately from guest verdict. The wrong-video-glyph control
keeps the guest PASS report but changes the expected pixel and must fail the
video assertion; matching hashes alone cannot satisfy it. See the current run's
`build/check/<run-id>/logs/s0-replay.log`,
`build/check/<run-id>/logs/s0-replay.control.log`, and
`build/check/work/s0-run-evidence.tsv`.

The same S0 suite exercises malformed/truncated/ambiguous/unsupported LoROM
refusals, failed reload preservation, copy immutability, creation and load
allocation twins, and report-buffer query/null/undersized cases. The exact case
and control sets are declared in the `s0-replay-*` comments in
`checks/inventory.tsv`; `inventory-lint` checks the manifest against those
comments and the current identity validates execution. The required default
control IDs are `content-hash`, `corrupted-event-order`, `dma-count`,
`dma-time`, `empty-expectation`, `equal-timestamp`, `exclusive-end`,
`impossible-guest-verdict`, `malformed-expectation`, `missing-expectation`,
`missing-guest-verdict`, `out-of-order`, `profile-mismatch`, `unit-mismatch`,
and `wrong-video-glyph`. The separate wrapper-control IDs are
`allocation-create-skipped-control`, `allocation-load-skipped-control`,
`count`, `guest-fail-wrong-expectation`, `missing`, `state-change-control`,
`stream-alias-control`, and `truncated`. Exact case and assertion IDs remain
the sorted manifest sets; the current record must show each one executed.

## C3, C4, event order and DMA

The selected C3 model closes a frame only at beam wrap from line 261 to line 0;
line 224 V-Blank sets its own state but does not close the frame. The seeded
phase calculation gives phase 258,567, a first partial interval of 98,801
clocks, then nominal intervals of 357,368 clocks. The source-built diagnostic
observes the first V-Blank and frame boundary, and the installed consumer checks
frame metadata and both partial and full intervals. These are model-consistency
observations, not a hardware timing capture.

For C4, the tested candidate snapshots the pad at V-Blank + 384 and publishes
at +4608; its busy interval is `[VBlank+384,VBlank+4608)`. It repeats once per
modeled field (357,368 clocks). Manual and auto reads check active-high pad
ordering and the same guest-visible `0x0a52` state. Before/start/after and
busy-end boundary cases, equal-timestamp insertion, queued input, lookahead and
instruction overshoot have separate assertions and negative controls. This
one-per-field recurrence replaces the older provisional 256-clock-multiple
constraint; 357,368 is not a multiple of 256, and no cited source establishes an
exact recurrence.

The original guest checks NMI/IRQ counts and same-time event order. DMA tests
check guest completion, held CPU time and input delivered during the transfer;
incorrect time/count controls fail. The timing candidates and implementation
rules are detailed in `docs/decisions/phase3-timing.md#beam-geometry-and-c3`,
`#c4-input-timestamps-and-ordering` and `#interrupts-and-dma`.

## Silent output and phase

The independent wide-integer oracle is
`samples_at(t)=floor((t-epoch)*4000/2684659)`, with epoch 0 and initial
remainder 0. It predicts 147 samples for the 98,801-clock first interval and
532 for a 357,368-clock interval. Split advances are checked against cumulative
counts at actual progress clocks; the runner separately records boundary count,
instruction-atomic overshoot and final cumulative count. The API returns four
zero bytes per sample frame and labels the output `audio=silent-count-model`.
Missing data, truncated buffer and wrong descriptor-count controls fail
independently.

This does not execute the SPC700 or IPL and does not execute a DSP, generate a
waveform, or establish an audio rate on hardware. APU ports use a labelled
open-bus shortcut. The seeded tag-3 beam phase is mapped modulo 357,368 into
line/horizontal coordinates; the sample epoch is independent and does not
modify the legacy power-on stream.

## Isolation, inherited regressions and rights

`s0-replay` includes fresh repeat and poisoned-state repeat, interleaved
instance isolation, refusal twins and allocation-failure twins. Earlier Phase 3
recorded 139 core test cases, 39 power-on golden rows, and 14 core mutants plus
the `none` control; the current required lane retains the core, seed, sample and
mini-vector, purity, wasm-object, rights and claim checks. The current clean run
and per-row logs are the evidence for this tested source tree; older focused
results remain historical context rather than a substitute for current-run
identity.

The current rights gate retains the locked denylist, detector controls and
history checks. Any historic false-positive disposition is tied to the exact
committed blob, path, line and literal match. No whole-file suppression or
history rewrite is used. The diagnostic-only claim cites `s0-source`,
`s0-profile` and `s0-replay` from the same clean run. It explicitly excludes
hardware/revision accuracy, commercial content, unimplemented audio, other
regions/mappings/peripherals/hosts, release qualification and G4 authority.

## Recommendation

Confirm the bounded, tested original-diagnostic software-model candidate below.
Its guest verdict, raw video, timestamped input and silent sample counts are
independently checked. Confirmation permits statements scoped to this candidate
only within the recorded evidence; it does not establish console timing or
hardware accuracy, game compatibility, full PPU/APU or audio accuracy, IPL
execution, release authority, or future profiles. The timing result remains
319.13 seconds against the unchanged 240-second loaded limit; the owner deferred
that aggregate exit gate to Phase 4, without authorizing another full run. G4
remains open until the owner decides on this exact candidate.

## Reviewed candidate and measured runtime result

The reviewed machine implementation is unchanged from clean `eadd786`. Of its
52 source/support paths, 50 remain byte-identical; the later profile-checker
compatibility fix and its documentation are covered by focused checks and the
independent security delta audit in `03-15-VALIDATOR-FIX.md` and `03-SECURITY.md`.
The full run did not test that later checker change. Run `20261111T215310Z-35116` passes all39requiredrows
and39controls, including the repaired L0 audio observer and proven NULL control,
current claims and identity. Code review has no open implementation finding,
validation finds ten automated requirements covered, and security retains all24
unique mitigation closures. G4 remains the actual owner profile decision.

The same log `build/lane-budget/03-preapproval.log` records 319.13 seconds, above
the 240-second loaded ceiling (sampled load 51.00 / 18 CPUs); the measured budget
verdict remains over. The owner subsequently deferred this aggregate Phase 3
exit gate to Phase 4, as recorded below and in
`docs/decisions/phase3-runtime-gate-proposal.md`. The bounded diagnosis found no
new core or checker regression and no measured optimization that closes the
79.13-second difference. No test, control, worker, threshold or extra full run
was authorized. The Phase 4 follow-up is tracked at
`.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md`; G4 remains
a separate pending owner decision.

## Evidence retention after the final correctness run

The canonical runner pruned the earlier `build/check/wr01-control-fix` focused
folder. The audits above describe the files available at their audit time;
those older logs are no longer claimed retained. The later source-bound clean
run independently exercises the repaired observer and NULL control and passes
all required checks/controls. Its results, 78 row/control logs, identity,
sidecar, timed log and exact copied-file hashes are preserved outside normal
check cleanup in `build/evidence/phase03-reviewed-eadd786/`. The archive manifest
and 52-path source manifest bind the tested implementation snapshot; the later
two-path checker/documentation delta is separately identified above. The
aggregate 319.13-second timing failure remains explicit; copies create no new
runtime evidence or permission.

## Actual owner runtime decision — 2026-11-11

Exact reply: "Defer timing gate to Phase 4 (Recommended)". The aggregate
required-check timing obligation is owner-deferred for Phase3 exit and carried
by `.planning/todos/pending/2026-11-11-qualify-required-lane-runtime.md` into
Phase4. Its319.13s/loaded240s result remains a failure against the unchanged
target; this is an explicit exit-policy deferral, not a passing measurement.
All required checks/controls,4jobs,row timeouts,14mutants+none and no-full-retry
stop remain. No security implementation risk is accepted or new resource window
granted. See the approved runtime decision for exact scope. G4 remains separate
and unconfirmed; only the owner can confirm the tested profile.

## G4 review packet — exact tested candidate

Recommendation: confirm this bounded original-diagnostic software-model profile.
Its guest verdict, raw video, timestamped input and silent sample counts are
independently checked, with code/security/coverage reviews complete. Confirmation
permits profile-scoped statements only within this recorded evidence and these
assumptions. It does not qualify console timing, games, full PPU/APU, audio
accuracy, IPL execution, a public release or future profiles. The aggregate
timing result remains over; only its Phase 3 exit effect was deferred.

| Field | Tested candidate and limits |
|---|---|
| Revision/timing | `model-not-qualified`; NTSC software model, 1,364 master clocks/line, 262 lines/field, 357,368 clocks/nominal field; no short or interlaced fields |
| Cartridge | Original source-built LoROM diagnostic only; no enhancement chip or SRAM; malformed/unsupported inputs visibly refused |
| Controller | One standard pad on physical port 1; manual serial and auto-poll captures checked from timestamped recordings |
| Video | 256×224 non-interlaced raw 15-bit output; restricted mode 0 BG1 2bpp; original PASS/FAIL glyphs and independent pixel checks |
| Audio/IPL | Counted silent S16LE stereo, labelled APU-port shortcut; no SPC700/IPL/DSP waveform executes, no audio-accuracy claim |
| Power-on | Seeded `poweron-v1` WRAM; tag 3 beam phase modulo 357,368; audio epoch 0/remainder 0 is independent of beam seed |
| SMP/DSP | Assumed master 21,477,272 Hz, SMP 1,024,000 Hz and DSP 32,000 samples/s; 4,000/2,684,659 samples/master; internally checked, not measured physical rates |
| C3/C4 | Frame closes at line 261-to-0 wrap; V-Blank alone does not close it. Timestamp ties apply before capture; auto-read starts at +384 and publishes at +4,608 once per modeled field. These values are model assumptions |
| Event/DMA | Due events precede bus effects; NMI precedes IRQ at instruction sampling; basic ascending-channel 8-clock/byte DMA model; no HDMA or cycle-accuracy claim |
| Evidence/authority | Clean tested implementation `eadd786`, run `20261111T215310Z-35116`, 39/39 required checks and controls pass; 319.13s/240s budget verdict remains over, with only its Phase 3 exit effect deferred; owner confirmed the exact candidate below, while no profile-scoped claim is active |

Candidate profile SHA-256 before any owner-confirmation marker:
`5ce80d0b3e7835c00e04c2d25f119693997d77d63522029395cbeb2590ccfcdd`.
The exact readable record is `profiles/s0-ntsc-lorom.profile`; timing/source
facts and assumptions are in `docs/decisions/phase3-timing.md`. Current correctness
logs/identity are archived at `build/evidence/phase03-reviewed-eadd786/`.
At packet presentation no G4 reply had been recorded; the subsequent owner
decision is recorded below.

## Actual G4 decision — 2026-11-11

The owner confirmed the exact bounded candidate presented above. Exact reply:
"hows it going whats next yes u can do that". In the context of the pending
G4 question, this was accepted as confirmation of the presented NTSC/LoROM
software-model profile, not as a broader authority decision.

- Local decision date: 2026-11-11 (`America/New_York`)
- Presented candidate profile SHA-256: `5ce80d0b3e7835c00e04c2d25f119693997d77d63522029395cbeb2590ccfcdd`
- Confirmed profile SHA-256 after its administrative status fields changed: `5271a745e58230037dfea980dfc0ea0dbaa31bebacc0d5b8d48aee969f359522`
- Tested machine implementation: `eadd786f3d818d60313f6c79735c88340e9f269e`; checker compatibility fix: `47b710f`
- Owner record: `docs/decisions/G4-first-profile.md`
- Post-confirmation checker bundle: `build/evidence/phase03-g4-confirmation/` (default, ready, confirmed, negative controls and claim lint)

The confirmed profile retains `hardware_revision=model-not-qualified` and
`profile_scoped_claims=none`. No hardware, game, full PPU/APU, or audio
accuracy claim is made. The 319.13s result remains over the 240s loaded target;
the separate Phase 4 deferral is unchanged and no full run was repeated.
G4 confirmation grants no release, license, hosting, publication, or protected
IPL authority. Phase 3 goal verification remains a separate step.

> Note (2026-12-02): the S0 profile hash quoted in this record (`5271a745...`) is historical. The APU labels were revised by `docs/decisions/G4-profile-revision-apu-labels.md`; this record stays valid for what it was.
