---
phase: "03"
slug: "s0-vertical-slice"
status: verified
threats_open: 0
threats_nonblocking_open: 0
threats_total: 24
asvs_level: 1
block_on: high
register_authored_at_plan_time: true
created: "2026-11-11"
---

# Phase 3 — Security

Independent typed `gsd-security-auditor` verdict: **SECURED**. This verifies the
23 implemented mitigations and one verified supply-chain scoped absence across
24 unique threats (18 high, 6 medium), covering all 38 authored plan rows. The
shared supply-chain threat has 15 separately reviewed contexts. No risk was
accepted and no Phase 3 threat is closed merely by transfer.

G4/PRF-05 remains an owner-dependent product decision. This audit verifies the
authority enforcement boundary; it does not confirm the profile, complete the
phase, establish hardware/game/audio accuracy, or grant IPL, license, hosting or
release authority.

## Trust Boundaries

| Boundary | Data / consequence |
|---|---|
| Host content and allocator to active instance | Bounds-first parsing, owned copies, transactional replacement and refusal continuation |
| Canonical per-instance machine state to mapped devices/output | Checked time, distinct input latches, resumable shared-bus DMA, bounded initialized frames and exact silent counts |
| Public observations to identity and diagnostic claim | Current-run exact content/profile/input/source and separate stream/semantic/control records |
| Engineering evidence to owner authority | Readiness remains distinct from exact recorded G4 confirmation and future independent gates |
| Local source/build to rights and dependency boundary | Original generators, locked denylist, exact historical dispositions and no new install surface |

## Threat Register

| Threat ID | Category | Component | Severity | Disposition | Mitigation and evidence | Status |
|---|---|---|---|---|---|---|
| T-03-01 | Elevation of privilege | facade/core imports | high | mitigate | Debug namespace rejection precedes defined-core acceptance; real defined debug-symbol plant and retained import controls pass. References: `checks/facade-imports.sh:163; c/core/sys.c:175`. | closed |
| T-03-SC | Tampering | Dependency and generated fixture inputs | high | mitigate | Verified scoped absence across all 15 contexts: no new external dependency/toolchain/install/fetch surface; original local C17 generator and existing tools only. References: `scripts/gen-s0.sh:25; scripts/lib/ensure-s0-fixtures.sh:13; full phase source scope`. | closed |
| T-03-02 | Repudiation | profile/timing evidence | high | mitigate | Complete fields, explicit assumptions, forged-confirmation/pending-claim controls and separate readiness preserve authority. References: `checks/s0-profile.sh:25,56,84,103; docs/decisions/phase3-timing.md:14`. | closed |
| T-03-03 | Tampering | original generated diagnostic | high | mitigate | Twice-built originals, independent header/vector/report inspection and exact source/output identities detect drift and wrong rows. References: `checks/s0-source.sh:73,85,124; checks/check-ledger.sh:169`. | closed |
| T-03-04 | Tampering | LoROM header/size parser | high | mitigate | Bounds-first strict loader refuses malformed/unsupported bytes before indexed reads or active-state mutation. References: `c/core/sys.c:243; tests/core/core_tests.c:2852`. | closed |
| T-03-05 | Information disclosure | ROM view and flat memory tail | high | mitigate | Mode-gated envelope, checked ROM offsets and field serialization exclude immutable ROM views; distinct modes/views tested. References: `c/core/sys.h:320; c/core/sys.c:53,288,835; c/core/bus.inc:103`. | closed |
| T-03-06 | Tampering | transactional S0 loader | high | mitigate | Validate, allocate and copy before active-session swap; refused loads and injected allocation failures preserve continuation twins. References: `c/facade/facade.c:106; consumer/tests/contract.c:1170,1310,1353`. | closed |
| T-03-07 | Information disclosure | guest report copy-out | high | mitigate | Only a fixed 16-byte WRAM report is copied; state/null/capacity, untouched undersize buffer and repeated-read contracts tested. References: `c/facade/facade.c:314; consumer/tests/contract.c:1092`. | closed |
| T-03-08 | Repudiation | hash-only guest success | high | mitigate | Nonempty semantic verdict expectations precede success digests; genuine failing guest cannot satisfy PASS expectation. References: `consumer/replay.c:703,762,892; consumer/expect.c:222; checks/s0-replay.sh:190`. | closed |
| T-03-09 | Denial of service | recording advance/overflow | medium | mitigate | Bounded ordered recording grammar, checked arithmetic, bounded lookahead, late-event/nonprogress refusal and absolute progress prevent unbounded replay. References: `consumer/recording.h; consumer/recording.c:66,151,258; consumer/replay.c:374,398,417,692`. | closed |
| T-03-10 | Denial of service | timeline fixed point/overflow | high | mitigate | Preflight time/event/audio/input arithmetic, finite catch-up, counter limits and sticky faults are checked at boundary-minus/equal/plus. References: `c/core/sys.c:385,428; c/core/sched.inc:32; tests/core/core_tests.c:4308,4677`. | closed |
| T-03-11 | Tampering | frame metadata and sample epochs | medium | mitigate | Exact boundary clock/duration, monotone frame identity and copied complete frame are independently checked; progress overshoot is separate. References: `c/core/sys.c:762; c/facade/facade.c:213; checks/s0-replay.sh:198`. | closed |
| T-03-12 | Tampering | interrupt read side effects and tie order | medium | mitigate | Settle-before-effect/read-before-ack and pure peek are tested with mapped accesses, late enable, ties and actual guest handlers. References: `c/core/sys.c:553,579; c/core/sched.inc:116; tests/core/core_tests.c:3402,3426,3831`. | closed |
| T-03-13 | Information disclosure | PPU memory and raw buffer bounds | high | mitigate | All render memory/output bytes initialized, bounded masked indexing and complete snapshot copy verified including wrap and edge pixels. References: `c/core/sys.c:138,151,508,532; tests/core/core_tests.c:3573; consumer/replay.c:212`. | closed |
| T-03-14 | Denial of service | DMA counts and hold fixpoint | high | mitigate | DMA size/time/hold/counters preflight, bounded byte service and lossless frame/target yield tested including zero count and near-u64 refusal. References: `c/core/sys.c:936,985,1001; tests/core/core_tests.c:4177`. | closed |
| T-03-15 | Tampering | DMA data path | high | mitigate | DMA uses shared bus read/write effects and initiator accounting; independent transfers plus guest transcript/readback/count controls pass. References: `c/core/sys.c:1034; c/core/bus.inc:221,268`. | closed |
| T-03-16 | Tampering | input queue/capture order | medium | mitigate | Queue validation is atomic; equal-time insertion precedes capture, pending state serialized and manual/auto boundaries tested publicly and in core. References: `c/core/sys.c:301,722; tests/core/core_tests.c:3474,4390`. | closed |
| T-03-17 | Tampering | sample count/phase arithmetic | high | mitigate | Checked quotient/remainder and exact event-time accumulation match independently authored core/host count, phase, range and output controls. References: `c/core/sys.c:350,716; tests/core/core_tests.c:4525; consumer/replay.c:157`. | closed |
| T-03-18 | Repudiation | silent APU shortcut labels | medium | mitigate | Mandatory silent-count-model/APU-shortcut/IPL-not-executed labels and diagnostic-only claim exclude waveform and hardware accuracy. References: `consumer/replay.c:733; checks/s0-replay.sh:175; claims/s0-diagnostic-001.claim`. | closed |
| T-03-19 | Information disclosure | instance state/resource aliasing | high | mitigate | Per-instance ownership, mutable-static rejection and live interleaving versus isolated reference compare report/progress/descriptors/raw streams; poison/alias controls pass. References: `c/facade/facade.c:18; consumer/tests/contract.c:1217`. | closed |
| T-03-20 | Tampering | reload/allocator atomicity | high | mitigate | Each create/load allocation site is actually injected; exact frees, caller-copy isolation, refusal twins and skipped-injection controls verified. References: `c/facade/facade.c:69,126; consumer/tests/contract.c:1310,1353,1393,1413`. | closed |
| T-03-21 | Repudiation | identity/inventory/claims | high | mitigate | Complete same-run inventories, exact source/profile/images/input/streams/semantics and prerequisite PASS rows bound; missing/partial/foreign controls and independent hashes verified. References: `checks/s0-replay.sh:645,685; scripts/lib/identity.sh:101; checks/identity-validate.sh:114`. | closed |
| T-03-22 | Denial of service | required-lane resource escalation | medium | mitigate | Four-job and 150/240 limits unchanged; same-log budget parser rejects missing/over evidence. Final clean loaded run 228.03s/240 passes; failed run retained. References: `checks/core-mutants.sh:44; checks/lane-budget.tsv; scripts/lane-budget.sh:66`. | closed |
| T-03-23 | Repudiation | G4 authority and profile identity | high | mitigate | Enforcement boundary closed: exact owner record/profile binding required, no forged record/scoped claim. Actual owner confirmation remains pending; initial target is not G4. References: `checks/s0-profile.sh:84,103; docs/decisions/phase3-initial-target-proposal.md:26`. | closed |

## Evidence basis — initial audit at bcc1ad9

For the initial audit, the auditor read all 15 canonical plans, 14 summaries, implementation scope and
current artifacts. Read-only recomputation matched all 51 reviewed source paths
to tested commit `bcc1ad94162d842864edf9fabf2bb8a7b90deea3`; subsequent changes
were planning metadata at that audit point. It independently matched the profile, spec,
generator/wrapper, report-reader, recording, sidecar, control log and all eight
generated/pass/fail/refusal image hashes. Scope/provenance is retained in
`/tmp/superfriendo-phase03-review-files.json` and
`/tmp/superfriendo-phase03-review-scope-provenance.json`.

Current run: `build/check/20261111T201229Z-22199/results.tsv`; 39 required rows
and all controls pass. `build/lane-budget/03-14.log` is the same clean run;
228.03 seconds passes the unchanged 240-second loaded limit. This is not an idle
budget pass. S0 evidence contains 95 passing assertion records, 17 public cases,
15 default controls, and a separate row with 17 passing assertions/eight controls.
No new runtime, vector, build, dependency or mutation run was performed for this
audit. Code/log verification is ASVS L1 authored-mitigation review, not an
unrestricted vulnerability scan or physical hardware qualification.

## Incoming Phase 2 facade transfer

The auditor independently confirmed debug namespace rejection precedes generic
defined-core acceptance, the plant calls a real defined core debug symbol,
requires its presence and exact `facade.debug-import` rejection, and retains
positive, host-import, allowlist-removal and section controls. Current facade and
public header expose no debug endpoint. The incoming historical Phase 2 transfer
is implemented here; it is outside the 24-threat Phase 3 denominator.

Historical evidence limit: the cited
`build/check/work/facade-imports-control-logs/debug-reference.old-miss.log` is
absent now. Do not claim it was independently inspected or remains retained.
The committed pre-fix checker at `ce65b8c` structurally demonstrates acceptance
of the defined symbol, and the current new-catch control is present and passing.
This leaves no current mitigation gap at ASVS L1. The accountable todo remains
pending final goal verification; do not rewrite the historical Phase 2 disposition.

## Rights dispositions and accountable prohibition review

The auditor verified actual Git blob/path/line/full-literal bindings for only:

- `458560d4f75f109cea828b4da62c4bd45402c2c0`, `checks/s0-profile.sh:39`.
- `2a455ed7b769b77af7a631fb95cad9ecf13484ca`, `checks/s0-profile.sh:40`.
- `820052d0db9d9ca2122ef3b2d17f3e6c829626fa`, `checks/s0-replay.sh:222`.
- `f32e65cf9e9dfd0979f72fb2d81ea953d6580373`, `checks/s0-replay.sh:233`.

Filtering additionally requires history kind and exact `rights.secret`/`assign`
finding. No live-file or whole-path exception exists. The locked `.gitignore`
denylist is byte-identical to the baseline; 35 detector cases include a distinct
same-path historical secret assignment that is still caught.

Unverified prohibition flags in plans 03-03/03-14 received accountable review:
original source/glyphs and ledger-bound generated-only content introduce no
protected ROM/IPL, private save or third-party diagnostic asset in reviewed
scope. This is provenance/tripwire evidence, not legal clearance. Runner, profile,
claim and authority checks keep repeatability/silent counts model-scoped and
initial-target delegation separate from G4. No fictitious wired-check descriptor
or silent dismissal is used. No unregistered flags were found; absent summary
Threat Flags sections were not treated as proof without code review.

## Accepted Risks Log

No accepted risks.

## Security Audit Trail

| Audit Date | Threats Total | Closed | Open | Run By |
|---|---:|---:|---:|---|
| 2026-11-11 | 24 | 24 | 0 | Independent gsd-security-auditor, gpt-6.1-sol/high |

## Sign-Off

- [x] All 24 unique authored threats and 38 plan rows accounted for.
- [x] Implemented mitigation and scoped absence counted separately; no accepted risks or Phase 3 transfers.
- [x] Blocking and nonblocking open counts are zero.
- [x] Exact evidence, loaded-only budget result and missing historical log caveat retained.
- [x] G4 remains open; no phase completion or qualification authority inferred.

**Approval:** security mitigation verification only, 2026-11-11.

## Post-review delta audit — SECURED

Independent gsd-security-auditor reviewed head `6a96f6f` after consumer fixes
`b6f3dfc` and `e7f627d`. All 24 unique closures / 38 authored rows remain closed:
23 implemented mitigations, one supply-chain scoped absence across 15 contexts,
no accepted risks, no Phase 3 transfers and no blocking/nonblocking open threat.

Exactly seven nonplanning paths changed from the initial tested candidate:
`checks/inventory.tsv`, `checks/l0-replay.sh`, `checks/s0-replay.sh`,
`consumer/expect.c`, `consumer/expect.h`, `consumer/replay.c`, `docs/checks.md`.
All seven current files matched immutable `e7f627d`. Core, facade/public API,
fixtures/profile/claim/generator, rights dispositions/denylist, import guard,
mutants, dependency/build and resource policy implementations are unchanged;
the other 19 threat closures retain their initial evidence.

| Threat | Delta verification | Status |
|---|---|---|
| T-03-08 | Both profiles use the shared observer and return on error before digest/totals; guest semantics remain before success digests. L0 negative controls require exact failure and no claimed-success output. | closed |
| T-03-17 | Descriptor/channel/format/payload validation precedes mutation; count compares to len/4 with checked counters; only validated samples accumulate. Existing rational/silence checks remain. | closed |
| T-03-18 | Candidate, silent-count, unexecuted IPL and open-bus APU labels remain; profile/claim unchanged. | closed |
| T-03-21 | Actual NULL/0/0 arguments checked before observer, marker only after acceptance, unapplied mutation refused; shell requires one marker and current inventory includes it. | closed |
| T-03-22 | Four jobs, fourteen mutants plus none, 150/240 ceilings unchanged. Explicit canonical regression command prevents the C17 no-op fallback and uses the same final required run. | closed |

Retained `build/check/wr01-control-fix/` identity and both S0 logs bind the
immutable fix tree `2f2276c9c82247eb90925d23efe2c38b2c694bbbff65806adff8cf14173a3452`
and build ID `2f2276c9c82247eb`. Both have exactly one observer acceptance marker;
the auditor matched all 16 current default control IDs and nine control-row IDs
to inventory. Validation auditor's current L0/CTest/profile/lint checks add
independent evidence. First-fix missing logs are not claimed inspected.

This delta performed no writes or new runtime checks. The old clean `bcc1ad9`
run is historical for the changed consumer; one final exact-candidate clean
required gate remains pending. No new rights exception, dependency, protected
asset or authority change was introduced, no unregistered flag found. The G4
record remains absent and `owner_confirmed=no`; the old import-log caveat stands.

## Security Audit 2026-11-11

| Metric | Count |
|---|---|
| Threats found | 24 |
| Closed | 24 |
| Open | 0 |
| Delta paths | 7 |

## Evidence retention after the final correctness run

The canonical runner pruned the earlier `build/check/wr01-control-fix` focused
folder. The audits above describe the files available at their audit time;
those older logs are no longer claimed retained. The later source-bound clean
run independently exercises the repaired observer and NULL control and passes
all required checks/controls. Its results, 78 row/control logs, identity,
sidecar, timed log and exact copied-file hashes are preserved outside normal
check cleanup in `build/evidence/phase03-reviewed-eadd786/`. The archive manifest
and 52-path source manifest bind the unchanged tested implementation. The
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

## Profile-validator delta audit — 2026-11-11

Independent gsd-security-auditor (gpt-6.1-sol/high) reviewed head
`11be948983c29393258ef49125b115b89085a8b2`, including checker fix `47b710f`
and its documentation. Verdict: SECURED; all 24 unique threats / 38 authored
rows remain closed, with no blocking/nonblocking open threat, accepted risk or
transfer. ASVS level 1; block threshold high.

T-03-02 and T-03-23 retain required fields, pending-claim refusal, readiness,
record existence, dated marker, matching profile/date, explicit decision,
reply, implementation/evidence references and exact profile-hash binding.
Default, ready and confirmed paths now validate the same bound confirmed data.
Scratch positive fixtures are isolated and labelled; they create no actual
owner authority. T-03-21 identity/control bindings and all other implementation
closures are unchanged. No dependency or unregistered flag was introduced.

The auditor independently matched 50 of the 52 preserved source-manifest paths;
only `checks/s0-profile.sh` and `docs/checks.md` differ from tested `eadd786`.
Retained focused logs under `/tmp/superfriendo-phase03-plan15-validator-fix/`
show the same synthetic fixture changing from confirmed/default/ready exits
0/1/1 to 0/0/0, with missing-field, pending-readiness/confirmation, missing-record,
malformed/mismatched-date, hash and pending-claim controls still detecting the
intended failures. Live readiness passes and confirmation refuses as pending.
The checker hash matches the focused report; the actual candidate hash remains
`5ce80d0b3e7835c00e04c2d25f119693997d77d63522029395cbeb2590ccfcdd`.

The actual G4 record is absent, owner confirmation remains no and scoped claims
remain none. The full correctness run covers `eadd786`, not this later checker;
its 319.13/240-second failure remains over under the explicit Phase3-only owner
deferral. Targets, checks/controls, fourteen mutants plus none, four jobs, row
timeouts and no-full-retry stop remain. The independent delta audit was read-only
and launched no tests, builds, lanes or probes. No phase completion is granted.

## Actual G4 reply reconciliation

The owner subsequently replied `hows it going whats next yes u can do that` to
the presented bounded-profile confirmation. The exact reply, local date,
presented and final hashes, tested implementation, evidence and authority limits
are recorded in `docs/decisions/G4-first-profile.md`. Only profile administrative
confirmation fields changed; machine values remain unchanged, revision remains
model-not-qualified and scoped claims none. Focused post-reply default, ready
and confirmed checks pass; negative controls and claim lint retain their expected
results in `build/evidence/phase03-g4-confirmation/`. This reconciles the actual
authority prerequisite of T-03-23; it changes no security implementation or risk
disposition. The independent delta audit above remains the review of the
unchanged checker. Runtime targets, failure/deferral and full-run stop remain.
