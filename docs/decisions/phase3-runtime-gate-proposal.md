# Phase 3 runtime-gate decision — approved deferral

status: approved-phase3-deferral
owner_decision: "Defer timing gate to Phase 4 (Recommended)"
owner_reply_date: 2026-11-11
recorded_at_utc: 2026-11-11T23:03:35Z
applies_to: Phase 3 aggregate required-check wall-time gate only

## Tested result

The completed, reviewed S0 diagnostic candidate at `eadd786` passes all 39
required checks and all 39 controls in clean run `20261111T215310Z-35116`.
Code review fixes, independent control verification, automated requirement
coverage and all 24 authored threat mitigations are complete. G4 profile
confirmation remains a separate owner decision.

The same log measures **319.13 seconds**, above the unchanged **240-second
loaded ceiling** (sampled load 51 on 18 CPUs). The earlier pre-review candidate
passed in 228.03 seconds at load 27.57. Broad slowdown supports host contention,
but the exact cause remains inconclusive. The budget verdict stays `over`.

## Bounded diagnosis

One permitted mutation-control profile took 3.827 seconds at load 12.20,
retaining all 139 isolated cases and both vector suites. Hosted/vector build
and link cost was 0.335 seconds. A separate comparison on 829 identical
historical blobs took 11.977 seconds for individual extraction versus 0.212
seconds for a binary-safe batch; every output byte matched.

The measured 11.766-second extraction saving does not establish recovery of
the 79.13-second gate overrun. No production optimization, detector rewrite,
package, persistent cache, extra concurrency, host change, process stop or
further full run was made. Both diagnostic probes are consumed.

## Approved owner decision

Accept the completed correctness/evidence run for Phase 3 and **defer its
aggregate required-check timing gate to an explicit Phase 4 follow-up**.
This changes whether the failed aggregate timing result blocks Phase 3 exit.
It does not turn that result into a pass or claim that performance complies.

Keep the numeric 150-second idle / 240-second loaded targets and the parser's
failed verdict. Retain every check/control, fourteen mutants plus the none
control, the four-job cap, individual check timeouts, source/identity/rights
checks and the full-run retry stop. No additional full run is proposed now.

The model scope and G4 decision are unchanged. This grants no hardware, game,
audio, release, license, hosting or protected-IPL authority. The candidate
continues to describe only the original diagnostic on the named software model.

The Phase 4 follow-up must establish a controlled, equal-workload baseline for
required-check wall time and evaluate the measured Git-batch opportunity.
Keep that harness cost separate from PRF-10's emulated-throughput benchmark;
this does not complete PRF-10 or add Python as a required dependency. Do not
silently forget the target or alter future resource policy.

## Alternatives

- Retain the timing gate and leave Phase 3 stopped. No acknowledgment is needed
  to preserve that stop; no blind retry or arbitrary host-readiness rule follows.
- Authorize one new bounded timing-confirmation experiment under existing
  limits, then stop without another retry if it fails. This is a new run window,
  not authority supplied by the completed diagnosis. It may still fail under
  changing host pressure and does not confirm G4.
- Scope a production Git-batch optimization with security/control review.
  Evidence currently supports about 12 seconds saved in the focused sample;
  it cannot be promised to close the full overrun. No such patch is applied.

## Authority

The owner selected the presented recommendation on 2026-11-11. Exact reply:

> Defer timing gate to Phase 4 (Recommended)

The question explicitly described the 319-second result versus the 240-second
loaded limit, all checks passing, the four-job cap and targets remaining, no
extra full runs, and profile confirmation as a separate decision. The reply
authorizes only this Phase 3 exit-condition deferral. The failed measured budget
verdict is retained; no runtime window is renewed, G4 is not confirmed and no
hardware, release, license, hosting or IPL authority is granted. Phase 3 still
requires the actual G4 decision before completion. This is a new Phase 3 owner
decision, not reuse of consumed Phase 2 allowances.

The exact current correctness logs, identity and copied-artifact hashes are
preserved at `build/evidence/phase03-reviewed-eadd786/`; the immutable tested
implementation is `eadd786f3d818d60313f6c79735c88340e9f269e`.
