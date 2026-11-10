# Phase 01 code review disposition

Review: `01-REVIEW.md` (standard depth, 70 files; 1 Critical, 6 Warning, 6 Info).
Recorded by the autonomous orchestrator after the fix pass. No re-review iteration was run; the
fixed tree was verified by `scripts/check.sh --lane required` (PASS 26/26, 26 controls).

| Finding | Severity | Disposition | Reference |
|---------|----------|-------------|-----------|
| CR-01 | Critical | fixed | ed30f81, 78f4627 (sentinel guard on `--out`, selftest cases; follow-up allows standalone `work/` residue) |
| WR-01 | Warning | fixed | b705c28 (video frame count before capture bound; long-run CTest cases) |
| WR-02 | Warning | fixed | d6f05e8 (event at `at == end` now refused as `recording.after-end`; the spec is silent, so this is a parser decision recorded here) |
| WR-03 | Warning | fixed | 5a031e9 (append-only `checks/inventory.ids` baseline) |
| WR-04 | Warning | fixed | f2751bc (`no-control:` rejected on required-lane rows) |
| WR-05 | Warning | open (owner decision) | `.gitignore` `id_*` hides `id_*`-named source and fixtures from git, the tree hash and the rights/ledger scans. The pattern is part of the locked D-26 denylist (pinned to 15 lines in `checks/check-rights.sh`) and also protects key files such as `id_rsa`, so narrowing it is not an autonomous change. |
| WR-06 | Warning | fixed | d07ff8b, 1b60790 (per-row process group on timeout) |
| IN-01 | Info | open | Rust residue (`scripts/lib/rust-env.sh`, `rust` branches in a few scripts, `tracer-rust` lane name) is dead code after G2. Tidy or keep as history: owner call. |
| IN-02 | Info | open | exported `xkq_core_l0_*` entry points trust caller preconditions; the facade guards both, not reachable through the public header |
| IN-03 | Info | open | `language-record` reports a shallow clone as `record.thresholds-changed` |
| IN-04 | Info | open | `libfuturo-spike.sh` hard-codes a user path and writes `--prefix` unescaped into CMake |
| IN-05 | Info | open | `replay.c` ignores `ferror`, reports malloc failure as `recording.limit` |
| IN-06 | Info | open | unquoted `set -- $(...)` in identity.sh, claim-check.sh, l0-controls.sh |
