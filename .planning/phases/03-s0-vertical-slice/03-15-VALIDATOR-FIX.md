# Phase 03 Plan 15: confirmed-profile validator compatibility

Status: focused checker fix completed; the subsequent G4 confirmation is recorded below.

## Finding and reproduction

The validator's `--confirmed` mode checked a valid confirmed profile and its
record, but the default and `--ready` modes rejected the same profile before
checking its binding. Those modes are used by existing required checks after
G4, so a correctly recorded owner decision would make the existing checks fail.

The regression was reproduced in an isolated synthetic project under
`/tmp/superfriendo-phase03-plan15-validator-fix/tmp/synthetic-confirmed-root`.
Its profile had `status=confirmed` and `owner_confirmed=G4:2026-11-11`; its
synthetic record contained a matching profile hash and was explicitly marked
`SYNTHETIC CHECK FIXTURE ONLY; no owner decision`. Before the fix, the original
checker produced:

| Mode | Exit | Result |
|---|---:|---|
| `--confirmed` | 0 | Synthetic record, date and profile hash matched |
| default | 1 | `s0.profile.confirmation-forged` |
| `--ready` | 1 | `s0.profile.confirmation-forged` |

The source used for this reproduction was SHA-256
`1cbbf480650481d7830819aa8ce171c872646456e1d3360bf5e70cbe4da2000b`.

## Fix and controls

The checker now distinguishes an unconfirmed candidate from a confirmed
profile. A confirmed profile must pass the readiness checks and the same exact
record/date/profile-hash binding in default, `--ready`, and `--confirmed`
modes. An unconfirmed candidate still requires `owner_confirmed=no`; pending
claims and missing readiness evidence are still rejected. Success messages
also report the bound-record state accurately.

The `--control` scaffold now builds fixtures under `CHECK_OUT/tmp` (default
`build/check/work/tmp`). It forces explicit pending fixtures for pre-G4
negative controls, and runs the positive confirmed-profile checks in a
separate scratch project. This keeps the controls valid after a real future G4
reply without reading or changing the live owner record.

The same synthetic confirmed fixture passes all three modes after the fix:

| Mode | Exit | Result |
|---|---:|---|
| `--confirmed` | 0 | Synthetic record, date and profile hash matched |
| default | 0 | Readiness evidence and record binding validated |
| `--ready` | 0 | Readiness evidence and record binding validated |

The controls also detected the intended reason for each invalid case:

- Missing required profile field: `s0.profile.missing-field`
- Pending profile passed to `--confirmed`: `s0.profile.confirmation-pending`
- Missing readiness evidence: `s0.profile.evidence-pending`
- Missing record: `s0.profile.g4-record`
- Malformed confirmation date: `s0.profile.confirmation-forged`
- Profile/record date mismatch: `s0.profile.g4-record`
- Profile hash mismatch: `s0.profile.g4-record`
- Profile-scoped claim while pending: `s0.profile.claim-before-g4`

`--control` intentionally exits 1 after printing
`s0.profile.control-detected`; the wrapper uses that exit code as the
success condition for its negative controls.

## Focused verification

Behavior and lint checks below ran as background shell jobs. The short
non-interactive syntax and diff checks ran directly in the shell. Logs are
retained under `/tmp/superfriendo-phase03-plan15-validator-fix/`.

| Check | Result |
|---|---|
| Synthetic `--confirmed`, default and `--ready`, same fixture before/after | Before: `0/1/1`; after: `0/0/0` |
| Live `/bin/bash checks/s0-profile.sh --ready` | Pass; G4 remains pending |
| Live `/bin/bash checks/s0-profile.sh --control` | Expected exit 1; all listed controls detected |
| Live `/bin/bash checks/s0-profile.sh --confirmed` | Expected refusal: `s0.profile.confirmation-pending` |
| `/bin/bash checks/claim-lint.sh` | Pass |
| `/bin/bash checks/bash32-compat.sh` | Pass |
| `/bin/bash checks/inventory-lint.sh` | Pass |
| `/bin/bash checks/check-rights.sh --history` | Pass; 359 files / 849 blobs scanned, four exact historical dispositions retained |
| `/bin/bash -n checks/s0-profile.sh` and `git diff --check` | Pass |

Checker source after the fix: SHA-256
`8178573e64d7d2d7eb7adc5d2efbc284e63ba7c5aa058c586daeaa8f741db3e2`.
The live candidate profile remains SHA-256
`5ce80d0b3e7835c00e04c2d25f119693997d77d63522029395cbeb2590ccfcdd`, matching
the evidence packet.

## G4 boundary and retained evidence

During the compatibility fix, no real `docs/decisions/G4-first-profile.md`
was created and the live profile remained pending. The later owner reply is
recorded in that file against the exact profile. The synthetic positive fixture
demonstrates checker compatibility and binding behavior only; it is not the
owner reply or authority evidence.

The previously recorded full candidate run remains historical evidence for
implementation `eadd786`, run `20261111T215310Z-35116`: 39 required checks and
controls passed, while its 319.13-second loaded time remains above the
240-second target and only that Phase 3 exit effect was deferred. This focused
checker change was not included in that run, and no full run was repeated.

The G4 packet and actual owner decision are recorded in `03-EVIDENCE.md` and
`docs/decisions/G4-first-profile.md`. The parent executor will perform fresh
goal verification before Phase 3 closes. This note documents the focused
checker fix and does not claim that goal verification has passed.

## Post-reply focused validation — 2026-11-11

After the actual owner reply, the live profile passed default validation,
`--ready`, and `--confirmed`; the control suite exited 1 as expected after
detecting its invalid-record and pending-claim cases; and claim lint passed.
The focused outputs are retained at `build/evidence/phase03-g4-confirmation/`
and are bound to checker source SHA-256
`8178573e64d7d2d7eb7adc5d2efbc284e63ba7c5aa058c586daeaa8f741db3e2`. No full
run or timing retry was performed. G4 is resolved for the bounded model only;
hardware qualification and parent goal verification remain separate.
