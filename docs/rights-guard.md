# Rights guard and fixture ledger

This is a tripwire, not legal clearance. It exists so that a commercial ROM, a private
save, a credential or protected firmware cannot enter the repository unnoticed by
accident. A matching hash, a ledger row or a fixture's presence is never permission to use
or redistribute anything: permission is an owner decision recorded in a committed decision
file (G3), and a tripwire cannot grant it.

Two checks and two controls make it up:

| Id | Lane | What it does |
|----|------|--------------|
| `check-ledger` | required | every binary and every fixture has a ledger row; every row hashes to its file or to its regenerated output |
| `check-rights` | required | detectors (a) to (f) below over the working set and, with `--history`, over every history blob |
| `rights-detectors` | required | builds temp repos at run time and proves each detector, the third-party gate and the positive cases |
| `gitleaks-advisory` | scheduled | optional `gitleaks` scan of git history; never required, its absence is printed |

## Enforcement set

Both checks read exactly `git ls-files -z -c -o --exclude-standard` of the repository
under test: tracked files plus untracked files that are not ignored. They never read,
hash, copy or list a git-ignored local file (the owner's private ROMs, saves and keys
stay private), and a ledger row may only point at a file inside this set. A tracked file
stays in the set even when its name matches an ignore rule, which is how a forced add of an
ignored name is caught. The `.gitignore` denylist block is accident prevention only.
Symbolic links are skipped, never followed out of the tree.

`--history` adds every blob from `git rev-list --objects --all` that is not already
in the index. The same detectors run on it and the finding is reported as
`rights.history` with the blob id, the path it had and the token the blob would have
carried. Four exact historical false positives are dispositioned: blobs
`458560d4f75f109cea828b4da62c4bd45402c2c0` at `checks/s0-profile.sh:39` and
`2a455ed7b769b77af7a631fb95cad9ecf13484ca` at `checks/s0-profile.sh:40` assign the
static `s0.profile.missing-field` refusal id to an awk-local variable named `token`.
They contain no credential. The `checks/s0-replay.sh` blobs `820052d0db9d9ca2122ef3b2d17f3e6c829626fa`
at line 222 and `f32e65cf9e9dfd0979f72fb2d81ea953d6580373` at line 233 assign a
fixed audio refusal label to a local named `token`. The history filter matches each
exact blob, path, line and `assign` pattern, and compares the full historical source
line to the reviewed literal before dispositioning it. The live checkers now call
refusal values `reason`. No file, other finding, or newer blob is exempted.
`rights-detectors` commits a
new secret-shaped assignment at the same path, removes it from the worktree, and proves
that the new history blob still fails. Controls build their repositories in temporary
directories at run time, so no
violating byte string is ever committed: blobs are synthetic pseudo-random bytes and
secret-shaped strings are assembled by concatenation inside the test script.

## Detectors

| Id | Looks for | Token |
|----|-----------|-------|
| (a) | the first 15 non-comment lines of `.gitignore` are the D-26 denylist block | `rights.gitignore` |
| (b) | case-insensitive extension denylist (`sfc smc swc fig sfrom srm sav spc zip 7z rar`) and secret file names (`.env`, `id_rsa`, `id_ed25519`, `.netrc`, `*.keystore`, `*.pem`, `*.p12`), over every path in the set; an empty file with a ROM extension is still caught | `rights.denylisted-name` |
| (c) | a header heuristic, archive magic and a size flag on binaries that are not ledgered | `rights.rom-header`, `rights.archive`, `rights.suspicious-size` |
| (d) | at least 2048 hex byte literals, a base64 run decoding to at least 2 KiB, or a hex digit run of at least 2 KiB in a text file | `rights.embedded-bytes` |
| (e) | token-shaped secrets (table below); only file, line and pattern id are printed, never the matched value | `rights.secret` |
| (f) | files whose sha256 equals an `origin=original` ledger row are exempt from (c) and (d) | none |

A "binary" is a file with a NUL byte in its first 8000 bytes, a binary extension, or
more than 4096 bytes of which over 30 percent are outside printable ASCII, tab, newline
and carriage return.

### Header heuristic (c), two tiers

For an unledgered binary, a 512-byte copier header is stripped first when the size modulo
1024 is 512. At each header offset `0x7FC0`, `0xFFC0` and `0x40FFC0` that fits in the file,
the guard reads the complement at `+0x1C` and the checksum at `+0x1E` (little-endian
16-bit values, the SNESdev ROM header layout: complement at `$FFDC`, checksum at `$FFDE` for
the `$FFC0` header).

- `tier=pair`: complement plus checksum equals `0xFFFF`.
- `tier=confirmed`: in addition, the 16-bit byte sum of the stripped file equals the checksum.
  The checksum and complement bytes always add `0x1FE` to the sum, so a self-consistent image
  sums to its own checksum.

Both tiers fail with `rights.rom-header`; the finding line carries `tier=` and `offset=`.
For a size that is not a power of two the byte sum follows the SNESdev ROM header page
("Checksum", "Computing the Checksum"; https://snes.nesdev.org/wiki/ROM_header, read
2026-11-09): take the largest power of two not above the size as the first part; pad the
remainder with zeros up to the next power of two and repeat it until it matches the first
part's size. A 48 KiB image is therefore 32 KiB plus 16 KiB counted twice.

Archive magic (zip, 7z, gzip, rar) is read from the first bytes of every file in the set.
The size flag fires for an unledgered binary of exactly 64 bytes, 2 KiB, 8 KiB or 32 KiB, or
of at least 32 KiB, and only when the file has no header tier and no archive magic. A
16-byte unledgered binary is not covered by the size rule; the ledger catches it as
`ledger.unlisted`.

### One primary finding per file

All hits for a file (or blob) are collected, then one is printed, chosen by this fixed
precedence:

`rights.rom-header` > `rights.archive` > `rights.denylisted-name` > `rights.secret` >
`rights.embedded-bytes` > `rights.suspicious-size`

Lower-ranked hits are counted in the summary line `RIGHTS findings=N suppressed=M` and
never printed as separate findings. Suppression only chooses which token names the file; the
file still fails whenever any token fires, so a suppressed hit can never make a file pass.
`rights.gitignore` is a repository-level finding, not a per-file one.

### Secret patterns (e)

Patterns use `grep -E` interval syntax (no `-P`) and need a stated minimum tail, so a bare
prefix such as `ghp_` or `AKIA` quoted in prose never matches.

| Id | Shape |
|----|-------|
| `pem` | a PEM private key header line (optionally with an algorithm word) |
| `aws` | `AKIA` followed by 16 upper-case letters or digits |
| `ghclassic` | `gh` plus one of `p o u s r`, an underscore, then 36 letters or digits |
| `ghfine` | `github_pat_` followed by at least 60 letters, digits or underscores |
| `slack` | `xox` plus one of `a b p r s`, a dash, then at least 10 letters, digits or dashes |
| `anthropic` | `sk-ant-` followed by at least 32 letters, digits, underscores or dashes |
| `google` | `AIza` followed by 35 letters, digits, underscores or dashes |
| `assign` | (case-insensitive) a word `password`, `secret` or `token`, then `=` or `:`, then a quoted run of at least 12 characters with no quote or space |

The script keeps these as concatenated fragments so that it does not match itself.

## Fixture ledger

`fixtures/LEDGER.tsv` is TAB separated with a header row and `#` comments. Columns:
`id path bytes sha256 kind origin storage source source_rev build_cmd toolchain license redistribution approval source_sha256 build_cmd_sha256`.
The last two are the generator and source hashes D-17 asks for.

- Fixtures are generated at check time from in-repo source by default (`storage=generated-build-only`).
  `checks/gen-l0-repro.sh` builds the `diag-l0` content twice, requires identical bytes, requires the
  hash to equal the ledger row and only then materializes it as `CHECK_OUT/fixtures/diag-l0.bin`.
  Checks read content only from that path.
- Row-aware multi-output generators receive `GSD_LEDGER_FIXTURE_ID` and
  `GSD_LEDGER_FIXTURE_PATH` when the ledger runner invokes them. They must accept only declared
  id/path pairs and write that row's exact bytes to the requested output path. Existing one-file
  generators may ignore these optional variables.
- `approval` uses `n-a-original` for the D-25 value written `n/a-original`, so each value is one token.
- Row order is irrelevant. Two rows with the same id or the same path are rejected
  (`ledger.duplicate`); two rows with an identical sha256 on different paths are allowed and reported
  as a `NOTE`.
- A binary or a file under `fixtures/` without a row fails as `ledger.unlisted`
  (licence-text copies under `fixtures/licenses/` need a row only when they are binary).
- `build_cmd` must be an existing repo script under `scripts/` or `checks/`, executed with an output
  path in a temp directory; free text is refused.

### Third-party rows

A third-party row passes only if every D-27 condition holds AND the decision file it names carries the
owner's approval bound to that exact row (D-23; owner acknowledgement DEV2-01 in
`docs/decisions/phase2-deviations.md`). The D-27 conditions are: approval (`owner:FILE` naming a
committed decision file), redistribution (`permitted`), a real SPDX licence id with a licence-text
copy at `fixtures/licenses/ID.txt`, a 40-hex `source_rev`, and a matching sha256. The binding is in the
decision file: the machine lines `gate=`, `decision=approved`, `date=YYYY-MM-DD` and a non-empty
`owner_reply=`, plus a line `fixture=<row id> source_rev=<row source_rev> sha256=<row sha256>`. Any
failure is `ledger.third-party-unapproved`, whose detail lists `d27-failed=` and a `binding=` value
(`decision-missing`, `decision-not-approved`, `fixture-unbound`, `sha-mismatch`, `rev-mismatch`). A hash
match alone is not permission, and with no approved decision file bound to the row the guard fails
exactly as it did before the binding existed (there is no global switch any more).

`checks/rights-detectors.sh` proves the binding both ways: `tp-approved` passes; `tp-hash-only`,
`tp-pending`, `tp-no-license-copy`, `tp-decision-missing`, `tp-decision-declined` and
`tp-decision-sha-mismatch` each fail with `ledger.third-party-unapproved`. Known limit, unchanged: an
agent can forge a text file with these lines. Real protection needs review or signing, which depends on
the CI and repository host decision (G5); until then review of the decision file is the control, and
`scripts/g3-precondition.sh` additionally checks that the committed G3 file is unmodified and that the
owner's replies are recorded in the planning files.

## Limits

- It cannot catch encrypted, XORed or split ROMs, ROMs compressed with a format other than the four
  archive magics above, or a ROM whose header checksum has been altered or removed.
- It cannot catch IPS or BPS patches, or save states that embed ROM bytes.
- The header heuristic needs a valid checksum pair; the size flag and the ledger are the fallback for
  anything else, and a small binary is controlled only by the ledger.
- A forged ledger row or approval cell is a text claim; review is the control.
- Ignored local files are never scanned, by design; the guard says nothing about them.
- gitleaks is advisory: a secret format outside the patterns above is only found there, and only when
  it is installed.
- The real control is: no binary without a ledger row, plus byte-reproducible regeneration of every
  generated fixture. This tripwire backs that up; it does not replace it, and it is not legal clearance.
