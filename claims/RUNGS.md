# Evidence rungs

A claim is one file `claims/ID.claim` in `key=value` form. It names a profile, a rung and
a not-tested list, and it cites inventory checks (`checks/inventory.tsv`) as evidence.
This file defines the rungs and the rules `checks/claim-check.sh` enforces. Nothing here
is a statement about hardware. The Phase 1 harness claim is diagnostic-only at rung L0.
Phase 2 adds L0 model-contract claims for the bus, power-on and scheduler, plus an L1
component-only CPU vector claim. No hardware profile is confirmed.

## The rungs are evidence kinds

The seven rungs name the KIND of evidence behind a claim. They are not a strength
ranking and the numbers are labels. In particular L2 and L3 are unordered: neither is
stronger than the other. A claim that cites both an L2 and an L3 check is refused
(`claim.rung-unordered`) until the owner defines an order.

Each rung below has two lines: the evidence that is admissible at that rung, and the
over-claim that stays forbidden at it.

| Rung | Name | Admissible evidence | Forbidden over-claim |
|------|------|---------------------|----------------------|
| L0 | diagnostic | The harness detects its own planted failures, and one recording and seed on a named profile give the same outputs on repeat runs; the core's model contracts match their own hand-derived expectations and mutants. | Anything about hardware, or about the behaviour of a real CPU, bus, picture unit or sound unit; an L0 claim about the core's own model contracts names them as a model (for example "the model bus contract"). |
| L1 | vectors | Agreement with the vector authors' model on the stated cases. | Timing, bus behaviour or hardware behaviour beyond the stated cases. |
| L2 | suite | Program-visible results of a named test suite. | Anything that is not a program-visible result of that suite. |
| L3 | register-rom | Only the quirk named in an authored note, shown by a ROM with a mechanical pass criterion. | A ROM with no mechanical criterion is an observation, not evidence; no wider quirk coverage. |
| L4 | replay | "This build, this recording, N frames" reproduces its recorded outputs. | Compatibility with anything beyond that recording. |
| L5 | owner-local | Informational runs on the owner's own machine and content. | Never cited by tracked docs or CI. |
| L6 | hardware | Comparison against real hardware. | Blocked until the owner decides; no claim may cite it. |

Note on L4 and owner-local claims: L4 means replay reproducibility against the repo's own model, not an independent oracle; expectations that are hand-derived inside the repo show model self-consistency only. Claims under `claims/owner-local` are citable only on their recorded run.

## Citation rule

A claim has `rung=Lk`. Each inventory check declares its own `rung` column. The claim
checker requires all of the following, and prints a `claim.*` reason token when one fails:

1. Every `evidence=` id is an inventory check id (`claim.evidence-unknown`).
2. Every cited check has a PASS record in the results of THIS run, read from
   `CHECK_RESULTS` (`claim.evidence-not-passed`). A claim never rests on an earlier run.
3. The claim `rung` equals the highest rung among its cited checks, and at least one cited
   check sits at that rung (`claim.rung-mismatch`). A rung above the evidence is inflation.
4. A claim citing both an L2 and an L3 check is refused (`claim.rung-unordered`).
5. The `profile` is `diagnostic-only` and the rung is L0; or `profiles/ID.profile` has
   `status=component-only` (a component claim naming no console, region or cartridge) and
   the rung is L0 or L1; or `profiles/ID.profile` has `owner_confirmed=G4:YYYY-MM-DD`
   (`claim.profile-unconfirmed`).
6. At least one `evidence=` line (`claim.no-evidence`) and at least one specific
   `not_tested=` line (`claim.not-tested-empty`); every required key is present
   (`claim.missing-key`).

7. A claim that cites an L3 check carries at least one `expected_note=docs/PATH` line naming
   a non-empty authored expected-result note under `docs/`; a missing, empty or out-of-tree
   note is refused (`claim.l3-no-expected-note`, FIX-05). A ROM without such a note is an
   observation, not evidence. The sweep proves the refusal on three mutants and accepts one
   positive control.

Repeated keys keep file order. Printed claim summary lines are sorted under `LC_ALL=C`.

## Limits of the claim lint

`checks/claim-lint.sh` is a tripwire, not a proof of honest wording. It is lexical:

- English only, ASCII case folding only.
- It misses synonyms, images, commit and pull request text, and non-English or
  homoglyph text.
- Quoting is a deliberate bypass: backtick spans and double-quoted spans are stripped
  before matching, so a banned phrase can be named when it is being discussed. Fenced
  code blocks in markdown are skipped for the same reason, and quoted owner replies
  (`owner_reply=` lines and `> owner: ` lines) stay verbatim and are counted, not linted.
- `claim-lint-allow: TERM -- REASON` on a line skips one term there; each use is counted
  in the output.

The positive structure does the real work: the profile, the rung, the not-tested list
and the cited checks that passed in the same run.
