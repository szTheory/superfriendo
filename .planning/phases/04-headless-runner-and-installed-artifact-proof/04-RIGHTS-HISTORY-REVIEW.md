# Rights History Optimization Review

**Reviewed:** 2026-11-13
**Baseline:** `9038d34eca8341323d61719d617b06bdc901224e`
**Scope:** `checks/check-rights.sh`, `checks/rights-history-unpack.c`
**Review type:** Focused read-only source review; no checks were run.

## Verdict: clean

No correctness, safety, path-handling, or Bash 3.2 portability defects found in the reviewed history extraction change.

Evidence:

- The new `history-map` retains the `cat-file --batch-check` object order, excludes indexed blobs as before, and preserves the original name/display fallback when adding each blob to the detector pipeline (`checks/check-rights.sh:190-231`).
- Batch mode is limited to nonempty history input and an available `clang`; otherwise extraction stays on the per-object `git cat-file blob` path. Batch command and unpacker failures stop the scan with exit 2, and every expected OID must have an extracted file before detector processing (`checks/check-rights.sh:203-230`).
- The unpacker opens the batch as binary, restricts output names to validated hexadecimal object IDs, accepts only blob headers, copies the declared byte count in bounded chunks, and rejects missing separators, truncated data, malformed headers, and output errors (`checks/rights-history-unpack.c:32-103`).
- The shell additions use Bash 3.2-supported constructs; no newer array, `mapfile`, or `readarray` feature is introduced. The temporary workspace remains covered by the existing cleanup trap.

The focused scan and detector controls were reported as already run by the task owner; this review did not rerun them.
