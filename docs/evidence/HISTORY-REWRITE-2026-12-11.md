# Public history rewrite — 2026-12-11

On 2026-12-11 the public repository's history was rewritten to remove the
`.planning/` directory from every commit. Planning artifacts now live in the
private repository `szTheory/superfriendo-planning`, mounted as a submodule; the
public repository carries only the submodule pointer.

## What changed

- `.planning/` files were removed from all 882 commits that contained them.
- Every commit SHA from the first `.planning` touch onward changed.
- The annotated tags `v0.1.0-preview.1` and `v0.1.0-preview.2` were re-pointed to
  the rewritten commits, and both GitHub releases were recreated at those tags.
- No code, test, fixture or evidence content changed. The module bytes, fixture
  hashes and release artifacts are unchanged; only the commit history was
  recomputed.

## Reading SHA references

Commit SHAs recorded in evidence documents, release notes and artifact
`source-commit.txt`/`build-info.txt` files **before 2026-12-11** refer to the
pre-rewrite history. They are historical and are not expected to resolve in the
public repository. The pre-rewrite history is preserved in the private planning
repository and in a local mirror backup taken before the rewrite.

If you need to correlate a pre-rewrite SHA with current code, the change it
describes is still present in the current tree; the rewrite removed only
`.planning/` content and recomputed the hashes.
