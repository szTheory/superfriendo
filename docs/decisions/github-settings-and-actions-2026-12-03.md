status: confirmed
date: 2026-12-03
attribution: owner-direct
gates: G10 (licence), G5 (sixth amendment, in docs/decisions/G5-hosting.md), G7 (public repository)

# GitHub settings, Actions enabled, Apache-2.0 chosen (2026-12-03)

Owner words (owner-direct, 2026-12-03): "yeah can u do all those github updates plz and we can enable actions now we dont need it disabled..... and yeah pick apache for license and u can follow ur recs fro th other stuff".

## 1. Licence (G10)

The owner picked Apache-2.0 (the packet's D1), chosen on its merits and not inherited from libfuturo. Counsel was not consulted; no legal review was obtained, and this is not legal advice. Wording that said "provisional / for the owner or counsel to confirm" now says "chosen by the owner 2026-12-03 (Apache-2.0); counsel review not obtained" in NOTICE, README, PROJECT, AGENTS, ROADMAP (G10 row), `docs/decisions/G10-licence.md` and the packet batch record. The LICENSE SHA-256 pin (`checks/check-ledger.sh`) is unchanged. GitHub now detects the licence as Apache-2.0 (read back).

## 2. Actions (G5 sixth amendment)

Recorded in `docs/decisions/G5-hosting.md`. The owner enabled Actions on the public repository and said it need not stay disabled. For this repository this supersedes the earlier "Actions disabled except one approved window, one run, no rerun" constraints; that history is kept.

Allowed now: `.github/workflows/required.yml` runs on push to `main`, on pull requests to `main`, and on manual dispatch. The workflow is unchanged, so its `workflow_sha256` binding is intact. It has `permissions: contents: read`, no secrets, and only `actions/checkout` and `actions/upload-artifact`, both pinned by SHA.

Cost and limits are unverified. Standard-runner minutes on a public repository are expected to be free, but macOS runner pricing for public repositories was marked unverified in the packet and is not claimed here. Account billing is unknown.

## 3. Settings applied and read back (applied by the main session through the API)

| Setting | Value |
|---------|-------|
| About description, topics | set; topics: snes, emulator, c17, deterministic, testing |
| Private vulnerability reporting | enabled |
| Secret scanning, push protection | enabled |
| Licence detected by GitHub | Apache-2.0 |
| Actions | enabled; `allowed_actions=selected`: GitHub-owned actions only, no verified-creator, no patterns |
| Fork pull request approval | `all_external_contributors` (was `first_time_contributors`) |
| Default workflow token | read |
| Workflow can approve PR reviews | no |
| Workflow runs so far | 8 |

The next push triggers the first hosted run on the then-current tree. That result is informative, not an error.

## 4. Still owner-only

- Trademark searches (G11): not done; not resolved here.
- Counsel review of the licence, if wanted.
- Branch protection or a ruleset on `main`, if wanted. Recommendation: a simple ruleset requiring the required-lane check once the hosted check name is known. Not created.
- Dependabot: disabled. Recommendation: leave it off; the repository has no package dependencies.

No tag, release, or binary distribution is authorised by this record.
