# Phase 3 runtime-gate proposal

status: proposed
owner_decision: pending
applies_to: Phase 3 preapproval aggregate wall-time gate only

## Concrete result

The reviewed original S0 diagnostic candidate at `eadd786` passes all39required
rows and39controls in clean run `20261111T215310Z-35116`. Code review fixes,
independent control verification, ten automated requirement coverage checks and
all24authored threat mitigations are complete. G4 profile confirmation remains
separate and pending.

The same measured log records319.13seconds, above the unchanged240-second loaded
ceiling (sampled load51 on18CPUs). The earlier pre-review candidate passed228.03s
at load27.57. No emulator/core correctness regression was found; broad slowdown
supports host contention, but exact causal decomposition remains inconclusive.
The failed budget verdict remains `over`, not a pass.

## Bounded diagnosis

The one authorized none-control profile took3.827s at load12.20, retaining139
isolated cases and mini/sample suites. Hosted/vector build-link cost0.335s.
A single same-input experiment on829historical blobs produced byte-identical
outputs: individual extraction11.977s versus binary-safe batch0.212s. The11.766s
saving is real for that experiment, but does not establish recovery of the79.13s
failed-run deficit. No production optimization, detector rewrite, package,
persistent cache, added concurrency, host setting change, process stop or further
full-lane run was made. Both diagnostic probes are consumed.

## Recommendation requiring an actual owner decision

Accept the completed correctness/evidence run for Phase3, and carry the
aggregate wall-time qualification as an explicit performance follow-up for
Phase4. Preserve the numeric150-second idle/240-second loaded targets and the
parser's honest failed verdict. This changes whether that aggregate timing
result blocks Phase3 exit; it does not change what passed, raise a limit or
assert performance compliance.

Retain all39required rows/controls, fourteen mutants plus none, four jobs,
row timeouts, source/identity/rights controls and the full-lane retry stop. No
additional full run is proposed now. G4, hardware/game/audio accuracy, release,
license, hosting and protected-IPL authority are unaffected. The software-model
scope remains limited to the tested original diagnostic.

The Phase4 follow-up must distinguish validation-harness wall time and controlled
host conditions from the emulated-throughput work of PRF-10. It must establish a
reproducible equal-workload baseline and evaluate the measured Git-batch
opportunity before any further resource or budget change. It does not mark
PRF-10 complete or silently add Python as a required dependency.

## Alternatives

- Retain the timing gate and keep Phase3 stopped. No confirmation is needed to
  preserve the stop, and no blind retry or arbitrary host-readiness rule follows.
- Authorize one new bounded timing-confirmation experiment with existing limits
  and an explicit no-further-retry outcome. That is a new run window, not already
  authorized by the completed diagnosis. It may still fail under changing host
  pressure and does not itself confirm G4.
- Scope a production Git-batch optimization and its security/control review.
  Current measurements support only about12seconds saved in the focused sample;
  the change cannot presently be promised to close the full overrun. No such
  implementation is applied by this proposal.

## Authority

This document records a recommendation only. Until an actual owner reply is
recorded, the Phase3 runtime gate stays failed, G4 is not confirmed, no full-lane
retry is renewed and Phase3 is not complete. Initial-target delegation and prior
Phase2 runtime allowances do not authorize this change.
