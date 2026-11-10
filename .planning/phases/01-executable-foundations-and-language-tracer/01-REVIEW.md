---
phase: 01-executable-foundations-and-language-tracer
reviewed: 2026-11-09T21:10:00Z
depth: standard
files_reviewed: 70
files_reviewed_list:
  - .gitignore
  - CMakeLists.txt
  - README.md
  - c/core/l0_core.c
  - c/core/l0_core.h
  - c/facade/facade.c
  - checks/alloc-injection.sh
  - checks/bash32-compat.sh
  - checks/build-relocate.sh
  - checks/check-ledger.sh
  - checks/check-names.sh
  - checks/check-rights.sh
  - checks/checker-selftest.sh
  - checks/claim-check.sh
  - checks/claim-lint.sh
  - checks/consumer-ctest.sh
  - checks/core-purity-mutations.sh
  - checks/core-purity.sh
  - checks/facade-imports.allow
  - checks/facade-imports.sh
  - checks/gen-l0-repro.sh
  - checks/gitleaks-advisory.sh
  - checks/identity-determinism.sh
  - checks/identity-validate.sh
  - checks/inventory-lint.sh
  - checks/inventory.tsv
  - checks/l0-controls.sh
  - checks/l0-replay.sh
  - checks/language-record.sh
  - checks/measure-tracer.sh
  - checks/poison-differential.sh
  - checks/refusal-twin.sh
  - checks/rights-detectors.sh
  - checks/seed-determinism.sh
  - checks/sha256-vectors.sh
  - checks/tests.expected
  - checks/wasm-core-object.sh
  - claims/l0-harness-001.claim
  - consumer/CMakeLists.txt
  - consumer/expect.c
  - consumer/expect.h
  - consumer/recording.c
  - consumer/recording.h
  - consumer/replay.c
  - consumer/sha256.c
  - consumer/sha256.h
  - consumer/tests/bad-recordings.sh
  - consumer/tests/contract.c
  - docs/adr/0001-prefix-probe.txt
  - docs/identifiers.tsv
  - fixtures/LEDGER.tsv
  - fixtures/l0/controls.txt
  - fixtures/l0/diag-l0.spec
  - fixtures/l0/expect-good.txt
  - fixtures/l0/good.xkqr
  - fixtures/sha256.vectors
  - include/xkq/xkq.h
  - profiles/diagnostic-only.profile
  - scripts/check.sh
  - scripts/gen-l0.sh
  - scripts/lib/identity.sh
  - scripts/lib/ledger.sh
  - scripts/lib/purity.sh
  - scripts/lib/reconcile.awk
  - scripts/lib/run-row.sh
  - scripts/lib/rust-env.sh
  - scripts/libfuturo-spike.sh
  - scripts/tree-hash.sh
  - tests/lint/bad/cases.txt
  - tests/lint/good/cases.txt
findings:
  critical: 1
  warning: 6
  info: 6
  total: 13
  necessity: 1
status: issues_found
---

# Phase 1: Code Review Report

**Reviewed:** 2026-11-09T21:10:00Z
**Depth:** standard
**Files Reviewed:** 70
**Status:** issues_found

## Summary

Reviewed the C17 core, facade, consumer (recording parser, expectation engine, SHA-256, replay and
contract binaries) and the shell check harness. The C code is in good shape. I built core, facade and
the replay consumer with ASan and UBSan (`-Wall -Wextra`, no warnings), ran the good fixture (all
assertions held), ran 1500 random mutations of the recording and the expectation file through it (no
crash, no sanitizer report; every exit code was 0, 1 or 2), and ran a `validate`-legal extreme content
(tpf 1, amplitude 32767, 400 samples per frame, latch 0xFFFF) with no sanitizer report. The core and
facade arithmetic, buffer rules and refusal ordering match `include/xkq/xkq.h` and
`fixtures/l0/diag-l0.spec`; I found no memory-safety defect reachable through the public header.

The defects are in the harness. One is a data-loss path in the canonical command (`--out` wipe). The
others are an expectation-engine observation that disagrees with what the consumer prints, a recording
grammar boundary that silently drops an event, two inventory-gate weaknesses that let a required check
lose its negative control or its tombstone without a failure, an over-broad `.gitignore` glob that hides
source and fixtures from the rights, ledger and tree-hash enforcement set, and a watchdog that does not
reliably stop a timed-out row's descendants.

Per the caller's note, the Rust residue is mentioned once (IN-01).

## Critical Issues

### CR-01: `scripts/check.sh --out DIR` runs `rm -rf` on any existing directory that does not contain the repository

**File:** `scripts/check.sh:36-41`
**Issue:** The only guard is `case "$ROOT/" in "$OA"/*)`, which refuses a directory that is an ancestor of
(or equal to) the repository. A directory that is *inside* the repository, or anywhere unrelated, is
deleted recursively with no marker, prompt or emptiness check. Reproduced in a scratch copy of the
harness: with `checks/inventory.tsv` and `checks/precious.txt` present, `bash scripts/check.sh --out checks`
printed a normal FAIL result and afterwards `checks/` held only `work/` and the run directory; both
files were gone. The same applies to `--out scripts`, `--out c`, `--out fixtures`, `--out .git`,
`--out ~/Documents` (not an ancestor of the repo), or a symlink to such a directory (`cd ... && pwd -P`
resolves it, so the target is wiped). The selftest (`checks/checker-selftest.sh`) never tries an
in-repo `--out`, so nothing guards this. Tracked source can be destroyed by a typo in a flag.
**Fix:** Only wipe a directory check.sh itself created: write a sentinel on creation and require it.
```bash
SENTINEL=.xkq-check-out
if [ -e "$OUT" ]; then
  OA=$(cd "$OUT" 2>/dev/null && pwd -P) || { echo "ENV: --out is not a directory: $OUT" >&2; exit 2; }
  case "$ROOT/" in "$OA"/*) echo "ENV: refusing to wipe $OA (contains the repository)" >&2; exit 2 ;; esac
  if [ -n "$(ls -A "$OA")" ] && [ ! -f "$OA/$SENTINEL" ]; then
    echo "ENV: refusing to wipe $OA: not empty and not created by scripts/check.sh" >&2; exit 2
  fi
  rm -rf "$OA"
fi
mkdir -p "$OUT/work" "$OUT/$RUN_ID/logs" || exit 2
: > "$OUT/$SENTINEL"
```
Add a selftest case that passes `--out` pointing at a non-sentinel directory with a file in it and
requires exit 2 and the file intact.

## Warnings

### WR-01: Expectation engine caps `video.frames` at 64 while the consumer prints the true count

**File:** `consumer/expect.c:214-231`
**Issue:** `expect_video_frame` returns at line 216 (`if (index >= EXPECT_MAX_FRAMES) return;`) before
`e->video_frames += 1u` at line 230, so the observed total stops at 64. `expect_audio_chunk` has no such
early return, so `audio.chunks` keeps counting. Reproduced: a 1000-tick recording (250 frames) with
`assert vf video.frames == 250` printed `video.frames=250` and then `ASSERT-FAIL vf ... got 64 expected
== 250`, while `assert ac audio.chunks == 250` passed. `expect.h` documents the limit of 64 only for the
per-frame fields (`fN`), not for the totals. The oracle is therefore wrong (fails a correct run) for any
run over 64 frames, and the two totals disagree with each other.
**Fix:** Count first, then bound-check the per-frame capture:
```c
void expect_video_frame(expect *e, uint64_t index, ...) {
  uint32_t j;
  e->video_frames += 1u;
  if (index >= EXPECT_MAX_FRAMES) return;
  e->frame[index].have = 1; ...
  /* drop the later `e->video_frames += 1u;` */
}
```
Add an expectation case with more than 64 frames to the control corpus.

### WR-02: A recording event at `at == end` is accepted but can never be applied

**File:** `consumer/recording.c:260`, `consumer/recording.h:12-14`, `consumer/replay.c:201-210`
**Issue:** The grammar says `at` is "at most `end`", and `rec_parse` only refuses `ev.at > out->end`. The
drive loop queues events with `at < t + units` over `t < end`, so an event at exactly `end` is never
queued, never counted in `events_applied`, and produces no refusal. Reproduced: `end=8` with
`at=8 port=0 state=00ff` replays with exit 0 and `progress.events_applied=0`. A recording that
silently discards one of its own inputs defeats the purpose of a strict-refusal parser, and the
`after-end` negative case only tests `at=65` against `end=64` (`consumer/tests/bad-recordings.sh:37`), so
the boundary is untested.
**Fix:** Refuse `ev.at >= out->end` as `recording.after-end` (and say "below `end`" in `recording.h` and
the spec), and add a boundary mutation (`at=64` with `end=64`) to `bad-recordings.sh`. Or, if events at
`end` are meant to be legal, drive the loop so they are queued and applied.

### WR-03: The inventory tombstone gate compares against `HEAD`, so it only works on an uncommitted edit

**File:** `checks/inventory-lint.sh:84-90`
**Issue:** The baseline for "a removed id needs a retired row" is `git show HEAD:checks/inventory.tsv`.
Once the removal is committed, HEAD equals the working tree and `removed-without-tombstone` can never
fire again; in CI (clean checkout of the commit under test) the gate is vacuous. The `--control` only
proves detection when a baseline that still lists the id is supplied by hand (line 77), not that the
default invocation can see a removal that has been committed. This is the check protecting the
"never silently drops a required check" claim in `checks/inventory.tsv:6`.
**Fix:** Pin the baseline to something that does not move with the commit under test, for example the
merge base with the default branch, a recorded ids list checked in separately (`checks/inventory.ids`,
append-only, linted for subset), or `--baseline` supplied by CI from the target branch. Make the lint
fail (not pass with an empty baseline) when a baseline is expected and cannot be read.

### WR-04: `no-control:` is accepted for any lane, so a required check can run without a negative control

**File:** `checks/inventory-lint.sh:59-62`, `scripts/check.sh:111-114`
**Issue:** The lint accepts `no-control: REASON` for every row, and the runner treats a non-blank reason
as `CTL=NONE` and passes the row (`checker-selftest.sh` even builds required rows that way,
`NOCTL`). The project rule is that every check has a negative control; today only
`gitleaks-advisory` (scheduled) and `measure-tracer` (measured) use it, but nothing prevents the next
required row from declaring `no-control: tested by hand` and passing. This is exactly the kind of oracle
that can never fail.
**Fix:** In `inventory-lint.sh` reject `no-control:` unless `lane` is one of `scheduled`, `measured`,
`owner-local`, `planned`, `retired` (token `inventory.control`), and mirror that in `scripts/check.sh`
(`E_CONTROL_MISSING` when `$lane = required` and `$ctl` starts with `no-control:`). Update
checker-selftest's synthetic rows to use a real control or a non-required lane.

### WR-05: `.gitignore` entry `id_*` silently hides source files and fixtures from git, the tree hash and the rights/ledger scans

**File:** `.gitignore:15` (also the pinned block in `checks/check-rights.sh:85`)
**Issue:** `id_*` is meant for SSH private keys but matches any file or directory named `id_...` at any
depth. `git check-ignore -v` confirms `c/core/id_table.c`, `checks/id_check.sh`, `docs/id_notes.md` and
`fixtures/id_x.bin` are all ignored. An ignored file is not tracked, is excluded from
`scripts/tree-hash.sh` (so the build id and identity record do not cover it), and "ignored files are
never read" by `check-rights.sh` and `check-ledger.sh`. A ROM or save named `fixtures/id_*.bin`
therefore bypasses the ledger-both-ways rule, and a source file with an id-flavoured name is compiled
locally but absent from the commit and from the identity hash.
**Fix:** Name the real key files: `id_rsa`, `id_dsa`, `id_ecdsa`, `id_ed25519` (and `id_*.pub` only if
wanted). The block is pinned to 15 lines in `check-rights.sh`, so change `EXPECT_BLOCK` and its control in
the same commit (the count becomes 18).

### WR-06: Row timeout stops only the direct child with `KILL`; descendants get a single `TERM` and may outlive the row

**File:** `scripts/lib/run-row.sh:14-19, 27`
**Issue:** On timeout the watchdog calls `kill_tree` (TERM to the child and the descendants found at
that instant) and, after 1 s, `kill -KILL "$CHILD"` only. A descendant that ignores or traps TERM (a
hung `cmake --build`, `ctest` or a sanitizer-built binary under `abort_on_error`) survives, keeps
writing to the row's log and `CHECK_OUT`, and can race the next row; a descendant forked after the
`pgrep -P` snapshot is missed entirely. The row is reported `E_TIMEOUT` while its work may still be
running, which also makes later rows' evidence unreliable.
**Fix:** Run each row in its own process group and signal the group: start it under `set -m`
(or `perl -e 'setpgrp; exec @ARGV'`) and use `kill -TERM -- -$pgid`, then `kill -KILL -- -$pgid` after the
grace period. Keep `kill_tree` as the fallback.

## Info

### IN-01: Phantom requirement — Rust skeleton residue still carried in scripts, lanes and the required lane

**File:** `scripts/lib/rust-env.sh:1-43`, `scripts/libfuturo-spike.sh:170-210,290-329`, `scripts/check.sh:17,31`, `checks/build-relocate.sh:29-33,49-54`, `checks/measure-tracer.sh:56-66,130-132,283-299`, `checks/poison-differential.sh:50-55,69`, `checks/language-record.sh:224-292`, `CMakeLists.txt:14-19`
**Category:** necessity
**Issue:** The Rust skeleton was deleted at gate G2 (`checks/inventory.tsv:32-36` retire six Rust rows; `rs/` does not exist), so
the `tracer-rust` lane name, `XKQ_CORE_IMPL=rust` branches, `--impl rust` routes, the `rs/` marker scan,
the T1..T8 Rust-column evaluator and `scripts/lib/rust-env.sh` can never execute meaningfully. The
required-lane row `language-record` also still depends on a planning file and on `docs/decisions/G1-toolchain.md`.
**Fix:** In one pass remove the Rust branches and the `rust-env.sh` helper, keep the retired inventory rows as tombstones, and decide whether
`language-record` stays a required row now that the decision is recorded.

### IN-02: Exported core entry points trust caller preconditions that cause out-of-bounds access if broken

**File:** `c/core/l0_core.c:155-190, 201-229`
**Issue:** `xkq_core_l0_advance` does not bound `units`; with `ticks_per_frame` 1 a call with `units > 64`
writes `adv_latch[64..]` past the array (the header says the caller checks 1..64). `xkq_core_l0_video_height`
and `xkq_core_l0_video_write` index `adv_latch[adv_frames - 1u]`, which wraps to index 0xFFFFFFFF when
`adv_frames == 0`. The facade guards both (`facade.c:115`, `:135`), and the core header is not installed, so
nothing reachable through `xkq.h` is affected; but `libxkq.a` exports the `xkq_core_l0_*` symbols and the
purity layers deliberately treat the core as untrusted-by-construction elsewhere.
**Fix:** Cheap defensive guards that keep the core import-free: clamp `units` to `XKQ_L0_MAX_ADVANCE` in
`xkq_core_l0_advance` (or cap `adv_frames` at the array size), and return `video_h` / write nothing in the
video readers when `adv_frames == 0`.

### IN-03: `language-record` reports an environment problem (shallow clone) as a content finding

**File:** `checks/language-record.sh:184-189`
**Issue:** `git cat-file -e "$tc^{commit}"` and `git merge-base --is-ancestor` fail on a shallow clone or a
detached checkout that lacks history, and both are reported as `record.thresholds-changed`, i.e. as if
the pre-registered thresholds had been edited. `check-rights --history` and `inventory-lint` have the same
dependence on full history but fail differently. The canonical command is meant to be the CI path.
**Fix:** Detect `git rev-parse --is-shallow-repository` (true) and exit 2 with `ENV: full history required`,
and document `fetch-depth: 0` for the CI job.

### IN-04: `libfuturo-spike.sh` hard-codes a user path and interpolates `--prefix` into CMake unescaped

**File:** `scripts/libfuturo-spike.sh:52, 283`
**Issue:** `LF=/Users/jon/projects/libfuturo` is a per-user default; a `--prefix` containing `"`, `$` or
`;` is written verbatim into the scratch `CMakeLists.txt` line `find_package(... PATHS "$PREFIX")`. Both are
confined to a scratch clone and an owner-run script, so impact is low.
**Fix:** Require `--libfuturo` (or read it from an env var) and escape the prefix with CMake `[=[ ]=]`
bracket arguments or refuse paths outside `[A-Za-z0-9._/-]`.

### IN-05: `replay.c` file and path handling is slightly loose

**File:** `consumer/replay.c:104-122, 394-404, 381-388`
**Issue:** (a) `read_file` never checks `ferror`, so a read error yields a truncated buffer that is then
judged as if it were the whole file. (b) A `malloc` failure in `read_file` returns NULL, and the caller
reports it as `recording.limit` (or `expect.syntax`). (c) When `--vectors` is omitted and `argv[0]` has no
slash (run via `PATH`), the vectors path becomes `sha256.vectors` in the current directory, so the
startup self-test that vouches for every digest reads whatever file is in the cwd.
**Fix:** Return an error code distinguishing unreadable, oversize and out-of-memory; check `ferror(fp)`;
resolve the executable directory from `argv[0]` only when it contains a slash and otherwise require
`--vectors`.

### IN-06: Unquoted word splitting and inherited stdin in a few harness loops

**File:** `scripts/lib/identity.sh:127`, `checks/claim-check.sh:339`, `checks/l0-controls.sh:71`, `checks/check-ledger.sh:119-170`
**Issue:** `set -- $(awk ...)` and `set -- $line` split and glob-expand file-derived text (claim fields,
`controls.txt` lines); a field containing `*` or a missing field shifts positional parameters and, under
`set -u`, an absent `$4` in `identity.sh:130` aborts the sourcing script. In `check-ledger.sh` the
generator subshells at lines 169-170 inherit the loop's stdin (`done < "$ROWS"`); a generator that reads
stdin would swallow the remaining ledger rows. All inputs are repository-controlled today.
**Fix:** `set -f` around the splits (or read with `IFS= read -r a b c <<<"$(...)"`), and add `< /dev/null`
to the generator invocations.

---

_Reviewed: 2026-11-09T21:10:00Z_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
