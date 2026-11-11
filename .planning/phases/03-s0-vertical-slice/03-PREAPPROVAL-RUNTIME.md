# Phase 3 preapproval runtime gate

The reviewed candidate `eadd786f3d818d60313f6c79735c88340e9f269e` passes every
required row/control in clean run `20261111T215310Z-35116`. Regression command
exits0; source/code/security/coverage checks have no open implementation finding.

The same log `build/lane-budget/03-preapproval.log` measures319.13seconds, above
the unchanged240-second loaded ceiling. Sampled load51.00 on18CPUs; user114.80s,
sys146.72s. This is a runtime gate failure, not accepted evidence of meeting the
budget. All39rows and39controls remain present. Slowest rows: mutants56s,
rights44s, ledger25s, core18s, checker-selftest17s.

No whole-lane retry is authorized by this diagnosis step. No threshold, worker,
control, dependency or persistent-cache policy changes. No proven abandoned
project process was found; unrelated host work is not stopped. The active
bounded diagnosis is `.planning/debug/phase3-required-runtime.md`.

G4 is not ready to ask while this engineering gate remains unresolved. Root is
continuing diagnosis; no owner input is needed for the read-only investigation.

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
