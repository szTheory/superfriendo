# The private planning repository

Planning artifacts (`.planning/`) live in a **private** repository,
[`szTheory/superfriendo-planning`](https://github.com/szTheory/superfriendo-planning).
The public repository carries only a submodule pointer, so planning notes, owner
observations, research and logs never enter public history again.

## Working with it

- **Clone the public repo with the submodule:**
  ```
  git clone --recurse-submodules https://github.com/szTheory/superfriendo.git
  ```
  If you cloned without it:
  ```
  git submodule update --init .planning
  ```
- **Commit planning changes** with the wrapper, not a bare `git commit`:
  ```
  scripts/planning-commit.sh "planning: <what changed>"
  ```
  It commits inside the submodule, pushes the private repo, and updates the public
  gitlink in one step. A bare `git commit` in the public repo sees a dirty
  submodule and does not commit its contents.

  Optional automation: point the public repo's hook path at a pre-commit hook that
  calls `scripts/planning-commit.sh` when `.planning` is dirty.

## What still works, and what changed

- **Required lane / CI:** the required lane runs without the submodule. CI checks
  out the public repo and does not init `.planning`; `checks/language-record.sh`
  reads the tracked `docs/language-decision.md`, and every other check skips or
  ignores `.planning`. Verified: `scripts/check.sh --lane required --require-clean`
  passes 55/55 with the submodule deinitialized.
- **`scripts/tree-hash.sh`** now hashes a submodule gitlink (the recorded commit)
  instead of refusing it, so `--require-clean` and the identity records work.
- **Scanners:** `check-names` skips `.planning`; `claim-lint` excludes it;
  `check-rights --history` still scans the public history's older `.planning` blobs
  (their dispositions remain). New planning content is **not** scanned by the
  rights guard — a privacy win, but the guard no longer covers planning.
- **Owner-local rows** that read `.planning` (the Phase 21 smoke, the G3 preconditions)
  need the submodule initialized; they are owner-local, never CI.

## Trade-offs

- Clones need `--recurse-submodules` (or an explicit `submodule update --init`).
- The private repo URL is visible in `.gitmodules` (the name, not the contents).
- The public repo's tree identity now includes the planning gitlink commit, so a
  planning commit changes the identity hash.
- **The old `.planning` history is still in the public repository's past.** Moving
  the directory to a private submodule removes it from the tip, not from history.
  Removing it from history is a separate, deferred decision.

## Privacy rule going forward

If a note is about the owner's library, machine, ROMs, saves, paths, logs or test
results, it belongs in `.planning` (private) or in an ignored local directory —
never in a tracked public file.
