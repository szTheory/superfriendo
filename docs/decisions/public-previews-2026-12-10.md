# Owner decision: public GitHub previews — 2026-12-10

**Status:** active
**Owner:** Jon (szTheory)
**Supersedes (narrowly):** the standing "no release, tag or binary distribution" gate,
for preview builds only.

## Decision

The owner authorizes **public GitHub pre-releases** of Superfriendo preview builds on
the existing public repository `szTheory/superfriendo`.

Each pre-release carries:

- the built artifact (for the Linux x86_64 preview: `xkq_libretro.so` and
  `xkq_libretro.info`),
- `SHA256SUMS`,
- the Apache-2.0 `LICENSE` and the repository `NOTICE`,
- a preview README stating the artifact's scope, limitations and load behaviour,
- `source-commit.txt` naming the exact source commit, and `build-info.txt` naming the
  compiler, container and build-config changes.

## Authority granted

- Creating git tags and GitHub Releases for **preview** builds.
- Uploading build artifacts to those releases.
- The release notes may describe what the core supports and does not support, and may
  state that it is experimental.

## Claim boundary (owner-selected, 2026-12-10)

- Preview documentation states: **experimental model core; no compatibility, accuracy,
  timing or audio-fidelity claim.**
- The owner's own Steam Deck / ES-DE test results are **not published** as compatibility
  observations unless the owner later decides otherwise. They are owner-local results.
- A preview is never described as a release, a stable API/ABI, or a compatibility list.

## Risks the owner accepted

1. **License is provisional.** Apache-2.0 was chosen on 2026-12-03 on its merits; counsel
   review has not been obtained. The owner accepts publishing under it before review.
2. **Name is not cleared.** "Superfriendo" is a working name; trademark clearance (G11) is
   open. The owner accepts publishing under it before clearance.
3. **Platform is unqualified.** The Libretro adapter was qualified on macOS arm64 only.
   The Linux x86_64 preview is built and smoke-tested, but is not qualified on Linux until
   it has been run on the owner's hardware and the results are recorded.
4. **Public artifacts may persist.** A deleted or unpublished release may still be cached,
   mirrored or downloaded. Treat publication as hard to reverse.

## Not authorized by this decision

- No commercial ROM, private save, credential or protected firmware in any artifact,
  release, repository file or CI job.
- No new dependency.
- No hosted CI workflow change beyond the release upload itself.
- No physical-hardware, accuracy, timing, audio-fidelity or commercial-compatibility claim.
- No lifting of the guarded-trial conditions: the trial still needs the owner's version-2
  request and revision-matched six-area evidence.
- No stable API/ABI promise. The facade remains experimental.

## Cadence (owner clarification, 2026-12-10)

The owner wants a **consistent cadence**: one public pre-release at the **end of every
milestone**, from a clean, verified tree — not mid-milestone.

Implications:

- A milestone-close release is cut only after the milestone audit, phase verification and
  cleanup have passed.
- Publishing a release also requires the milestone's source commits to be public. As of
  2026-12-10 `origin/main` is 638 commits behind local `main`; the milestone-close release
  therefore includes an explicit owner-authorized push of `main` and the release tag.
- A mid-milestone build may be prepared and verified for owner-local testing, but it is not
  published under this decision.

## Evidence of owner intent

- Direct owner message, 2026-12-10: "I want Superfriendo to start publishing early,
  frequent public GitHub previews."
- Owner answer to the distribution-authority question, 2026-12-10: "Public pre-releases".
- Owner answer to the claim-scope question, 2026-12-10: "No compatibility claim".
