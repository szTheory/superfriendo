# Phase 02 cross-phase regression evidence

The final clean-tree canonical required run `20261111T005608Z-80249` already
executed every prior-phase required inventory row and its negative control on the
final implementation. No behavior-bearing implementation/check/test/fixture/profile/claim source
changed after tested head `e30ed59`. The later `sys.h` fault-code comment correction
has identical preprocessed tokens and macro definitions (see `02-REVIEW-FIX.md`);
other subsequent edits are planning/documentation.
The Phase 1 inventory was read from the commit that last wrote its verification
report (`2272b6f399e4b25811815305b5425fcc62bcd172`). Programmatic comparison found all 26 prior required rows
and controls PASS in the final Phase 2 results. The completion sentinel is:

```text
RUN-COMPLETE required=36 passed=36
```

This is the prior-phase regression gate covered by the same real canonical run,
not a skipped or inferred test. No redundant full-lane invocation was needed.
It makes no claim about planned/retired rows or hardware accuracy.

| Prior required row | Current result | Control |
|---|---|---|
| `checker-selftest` | PASS | PASS |
| `bash32-compat` | PASS | PASS |
| `inventory-lint` | PASS | PASS |
| `gen-l0-repro` | PASS | PASS |
| `check-ledger` | PASS | PASS |
| `check-rights` | PASS | PASS |
| `rights-detectors` | PASS | PASS |
| `core-purity` | PASS | PASS |
| `core-purity-mutations` | PASS | PASS |
| `facade-imports` | PASS | PASS |
| `wasm-core-object` | PASS | PASS |
| `build-relocate` | PASS | PASS |
| `sha256-vectors` | PASS | PASS |
| `l0-replay` | PASS | PASS |
| `consumer-ctest` | PASS | PASS |
| `check-names` | PASS | PASS |
| `l0-controls` | PASS | PASS |
| `seed-determinism` | PASS | PASS |
| `poison-differential` | PASS | PASS |
| `refusal-twin` | PASS | PASS |
| `alloc-injection` | PASS | PASS |
| `identity-determinism` | PASS | PASS |
| `language-record` | PASS | PASS |
| `claim-lint` | PASS | PASS |
| `claim-check` | PASS | PASS |
| `identity-validate` | PASS | PASS |
