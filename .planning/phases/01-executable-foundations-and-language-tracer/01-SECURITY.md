---
phase: "01"
slug: executable-foundations-and-language-tracer
status: secured
# threats_open = count of OPEN threats at or above workflow.security_block_on severity (the blocking gate)
threats_open: 0
asvs_level: 1
created: "2026-11-09"
---

# Phase 01 — Security

> Per-phase security contract: threat register, accepted risks, and audit trail.
> Audited at commit 2272b6f by `gsd-security-auditor` (register authored at plan time; ASVS level 1; block_on high).
> Runtime evidence: `scripts/check.sh --lane required` PASS (26/26 required, 26 controls).

---

## Trust Boundaries

| Boundary | Description | Data Crossing |
|----------|-------------|---------------|
| content bytes to core (`xkq_load`) | Host-supplied content crosses the C facade into the host-free core | untrusted bytes, validated before allocation |
| recording / expectation files to consumer | Recording and expectation parsers read untrusted text | strict grammar, bounded, exit 2 on deviation |
| inventory rows to shell | `cmd` and `control_cmd` fields are executed by the check runner | repository-tracked command text |
| working tree and git history to rights guard | ROMs, firmware, secrets must not enter source | file bytes, names, history blobs |
| scratch libfuturo clone to owner checkout | Gate 2a spike must not alter the owner's libfuturo checkout | git HEAD and status fingerprints |
| network to scratch dirs | Pinned fetches only (libfuturo's nesturbator commit, Corrosion commit) | source archives, hash/commit pinned |
| owner replies to records | Prefix, deviations, G1, G2 decisions recorded verbatim | owner decision text |

---

## Threat Register

Status `CLOSED (SUP)` means superseded: the Rust skeleton was deleted at gate G2 (commit 1beb67b); `scripts/bootstrap-rust.sh` and `rs/` are no longer in the tree. `T-01-SC@NN` is the supply-chain row that appears in every plan, labelled by plan.

| Threat ID | Category | Component | Severity | Disposition | Mitigation / evidence | Status |
|-----------|----------|-----------|----------|-------------|-----------------------|--------|
| T-01-01 | Spoofing | prefix choice | medium | mitigate | `docs/adr/0001-prefix-probe.txt` (7 registries), ADR quotes owner reply, G11 stays open | closed |
| T-01-02 | Tampering | prefix probe file | low | accept | counts and URLs only | closed (accepted) |
| T-01-44 | Repudiation | locked-decision amendment | medium | mitigate | `docs/decisions/phase1-deviations.md` (AMD-01/02, DEV-01..03 ack=yes) | closed |
| T-01-SC@01 | Tampering | installs | low | accept | no dependency manifest tracked | closed (accepted) |
| T-01-03 | Tampering | bootstrap-rust.sh download | high | mitigate | hash-pinned bootstrap (superseded) | closed (SUP) |
| T-01-04 | Elevation | bootstrap side effects | medium | mitigate | superseded | closed (SUP) |
| T-01-SC@02 | Tampering | installs (G1 hash pins) | high | mitigate | superseded | closed (SUP) |
| T-01-05 | Tampering | inventory command execution | medium | mitigate | `scripts/check.sh:146-161`, `scripts/lib/run-row.sh:46` | closed |
| T-01-06 | Repudiation | results.tsv | medium | mitigate | `scripts/check.sh:36-53,77`, `scripts/lib/reconcile.awk` | closed |
| T-01-07 | Denial | hanging row | low | mitigate | `scripts/lib/run-row.sh` watchdog plus process group (WR-06 fix d07ff8b) | closed |
| T-01-SC@03 | Tampering | installs | low | accept | runner uses bash, awk, sort, git only | closed (accepted) |
| T-01-09 | Tampering | `xkq_load` validation | high | mitigate | `c/core/l0_core.c:22-43`, `c/facade/facade.c:86-91`, `-fno-sanitize-recover=all` | closed |
| T-01-10 | Info disclosure | copy-out | medium | mitigate | `c/facade/facade.c:144,170`, byte-wise writes in `l0_core.c` | closed |
| T-01-11 | Spoofing | relocated consumer | medium | mitigate | `consumer/CMakeLists.txt:19` NO_DEFAULT_PATH, `checks/build-relocate.sh` | closed |
| T-01-SC@04 | Tampering | installs | low | accept | no package manager | closed (accepted) |
| T-01-08 | Tampering | recording parser | high | mitigate | `consumer/recording.[ch]`, 18 refusal ids, one CTest per id | closed |
| T-01-41 | Repudiation | skipped or uninventoried test | medium | mitigate | `checks/consumer-ctest.sh:62-80` | closed |
| T-01-SC@05 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-13 | Tampering | expectation parser | medium | mitigate | `consumer/expect.c`, exit 2 on `expect.syntax` | closed |
| T-01-14 | Spoofing | SHA-256 helper | medium | mitigate | startup self-test, `fixtures/sha256.vectors`; integrity only, not a security control | closed |
| T-01-SC@06 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-12 | Repudiation | oracle that never fails | high | mitigate | `fixtures/l0/controls.txt`, `checks/l0-controls.sh` | closed |
| T-01-42 | Tampering | uninitialised state | medium | mitigate | `checks/poison-differential.sh`, marker in `l0_core.c` | closed |
| T-01-SC@07 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-15 | Tampering | `xkq_load` on refused content | high | mitigate | validate, copy, then swap; refusal twin in `consumer/tests/contract.c` | closed |
| T-01-16 | Denial | allocation failure paths | medium | mitigate | ordinal-sweep hook, leak oracle, never-free control | closed |
| T-01-17 | Info disclosure | copy-out on failure | low | mitigate | sentinel/untouched checks in `contract.c` | closed |
| T-01-SC@08 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-18 | Tampering | core host independence | high | mitigate | `scripts/lib/purity.sh`, `checks/wasm-core-object.sh`, `checks/facade-imports.sh`, mutation controls | closed |
| T-01-19 | Elevation | asm / system registers | medium | mitigate | mnemonic scan; residual named in the log | closed |
| T-01-SC@09 | Tampering | installs | low | accept | llvm@21 is an install hint only | closed (accepted) |
| T-01-20 | Info disclosure | ROM/firmware/secret in tree or history | high | mitigate | `checks/check-rights.sh`, `checks/check-ledger.sh`, rights-detectors, `docs/rights-guard.md`; narrowed by WR-05 (see Open items) | closed |
| T-01-21 | Spoofing | forged ledger approval | medium | accept | `THIRD_PARTY_ENABLED=0`; residual stated in `docs/rights-guard.md` | closed (accepted) |
| T-01-22 | Info disclosure | secrets in output | medium | mitigate | matched text dropped; gitleaks `--redact` | closed |
| T-01-23 | Tampering | ledger `build_cmd` | medium | mitigate | `checks/check-ledger.sh:145-150`, temp-dir output | closed |
| T-01-45 | Denial | false-positive secret | low | mitigate | bare-prefixes control | closed |
| T-01-SC@10 | Tampering | installs | low | accept | gitleaks optional, never installed | closed (accepted) |
| T-01-24 | Repudiation | claim cites stale evidence | high | mitigate | `checks/claim-check.sh` reads this run's results | closed |
| T-01-25 | Spoofing | forged profile confirmation | medium | accept | requires `owner_confirmed=G4:DATE`; text file can be forged, documented | closed (accepted) |
| T-01-26 | Info disclosure | brand over-claim | medium | mitigate | `checks/claim-lint.sh`, `checks/check-names.sh`, README non-affiliation line | closed |
| T-01-SC@11 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-27 | Spoofing | stale or foreign artifact | high | mitigate | `checks/identity-validate.sh` | closed |
| T-01-28 | Info disclosure | identity record | medium | mitigate | path-leak check, `-ffile-prefix-map` | closed |
| T-01-29 | Repudiation | record self-reference | low | mitigate | `scripts/lib/identity.sh`; record outside the tree hash | closed |
| T-01-SC@12 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-30 | Tampering | owner libfuturo checkout | high | mitigate | `scripts/libfuturo-spike.sh` fingerprint guard, `clone --local`, no push | closed |
| T-01-31 | Repudiation | thresholds moved | medium | mitigate | `checks/language-record.sh`, `thresholds_commit` | closed |
| T-01-32 | Tampering | scratch network fetch | low | accept | pinned nesturbator commit in a scratch dir | closed (accepted) |
| T-01-SC@13 | Tampering | installs | low | accept | as above | closed (accepted) |
| T-01-33 | Tampering | toolchain acquisition | high | mitigate | superseded | closed (SUP) |
| T-01-34 | Elevation | unsafe in Rust facade | medium | mitigate | superseded (`rs/facade` removed) | closed (SUP) |
| T-01-SC@14 | Tampering | installs (cargo) | high | mitigate | superseded | closed (SUP) |
| T-01-35 | Tampering | crate dependencies | medium | mitigate | superseded | closed (SUP) |
| T-01-43 | Repudiation | Rust/C divergence | medium | mitigate | superseded (rows retired as tombstones) | closed (SUP) |
| T-01-SC@15 | Tampering | installs (cargo) | high | mitigate | superseded | closed (SUP) |
| T-01-36 | Tampering | owner libfuturo checkout | high | mitigate | same evidence as T-01-30 | closed |
| T-01-37 | Tampering | Corrosion fetch | medium | mitigate | commit-pinned in scratch clone only; Rust-only route now dead code | closed |
| T-01-38 | Repudiation | verdict vs evidence | medium | mitigate | `checks/language-record.sh` mechanical evaluator | closed |
| T-01-SC@16 | Tampering | installs | high | mitigate | Corrosion pinned; cargo routes superseded | closed |
| T-01-39 | Spoofing | G2 confirmation | high | mitigate | `LANGUAGE-DECISION.md` status=confirmed with verbatim owner reply | closed |
| T-01-40 | Repudiation | silently dropped checks | medium | mitigate | `checks/inventory-lint.sh`, append-only `checks/inventory.ids`, tombstones | closed |
| T-01-SC@17 | Tampering | installs | low | accept | as above | closed (accepted) |
| WR-05 | Tampering / Spoofing | `.gitignore` `id_*` vs rights, ledger, identity | medium | none (owner decision) | `id_*` hides `id_*`-named files from git, the tree hash and the rights/ledger scans | open — below high threshold (non-blocking) |

*Status: open · closed · open — below high threshold (non-blocking)*
*Severity: critical > high > medium > low — only open threats at or above `workflow.security_block_on` count toward threats_open*
*Disposition: mitigate (implementation required) · accept (documented risk) · transfer (third-party)*

---

## Accepted Risks Log

The 17 `accept` rows below were accepted at plan time in each PLAN `<threat_model>` with the rationale there. They were not individually acknowledged by the owner in a separate reply; the auditor checked the facts those rationales depend on (no dependency manifest is tracked; no script runs `npm`, `pip`, `brew install` or `cargo install`).

| Risk ID | Threat Ref | Rationale | Accepted By | Date |
|---------|------------|-----------|-------------|------|
| AR-01 | T-01-02 | probe file holds counts and URLs only | plan 01-01 | 2026-11-09 |
| AR-02 | T-01-21 | third-party ledger rows disabled by constant; forgeable approval text documented | plan 01-10 | 2026-11-09 |
| AR-03 | T-01-25 | profile confirmation is a text line; structural G4 stop; forgery documented | plan 01-11 | 2026-11-09 |
| AR-04 | T-01-32 | only libfuturo's own pinned fetch, inside a deleted scratch clone | plan 01-13 | 2026-11-09 |
| AR-05 | T-01-SC@01, @03..@13, @17 | no package-manager installs or dependency manifests in those plans | plans 01-01, 01-03..01-13, 01-17 | 2026-11-09 |

---

## Open items (non-blocking, below high threshold)

- **WR-05 (medium):** `.gitignore:15` `id_*` matches any `id_*` path. Verified with `git check-ignore` on `c/core/id_table.c`, `fixtures/id_x.bin`, `docs/id_notes.md`, `checks/id_check.sh`. Such files are left out of the rights scan, the ledger check and the tree hash, and a local `id_*` source file could be compiled without being covered by the identity hash. Mitigating facts: an ignored file is not committed, `git add -f` brings it back into the scan, `CMakeLists.txt` lists sources explicitly, and no `id_*` file exists today. The `id_*` pattern is part of the locked D-26 denylist and is pinned to 15 lines in `checks/check-rights.sh`; narrowing it is an owner decision. Suggested fix: list the real key names (for example `id_rsa`, `id_ed25519`) and update `EXPECT_BLOCK` in `checks/check-rights.sh` together.
- **Rust toolchain still on disk (residual, not a mitigation):** the pinned toolchain remains in the git-ignored `.toolchain/` (about 546 MiB). No check uses it. Remove with `rm -rf .toolchain` if not wanted.
- **Dead Rust branches (IN-01):** `scripts/lib/rust-env.sh`, the rust routes in `scripts/libfuturo-spike.sh`, and Rust branches in `checks/measure-tracer.sh` and `checks/build-relocate.sh` remain and fail closed because `rs/` is absent.
- **IN-04, IN-06 (Info):** hard-coded user path and unescaped `--prefix` in `libfuturo-spike.sh`; unquoted `set -- $(...)` in three harness scripts. Not mapped to registered mitigations.

---

## Security Audit Trail

| Audit Date | Threats Total | Closed | Open | Run By |
|------------|---------------|--------|------|--------|
| 2026-11-09 | 62 (plus WR-05) | 62 | 0 blocking (WR-05 open, non-blocking) | gsd-security-auditor (autonomous run) |

---

## Sign-Off

- [x] All threats have a disposition (mitigate / accept / transfer)
- [x] Accepted risks documented in Accepted Risks Log
- [x] `threats_open: 0` confirmed
