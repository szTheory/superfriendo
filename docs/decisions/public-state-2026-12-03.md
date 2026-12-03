status: confirmed
decision: public-state-and-community-files
owner_reply_date: 2026-12-03
owner_reply: "yeah all that stuff is fine and u can update the agents it's public now... i just changed it."
owner_reply_attribution: owner-direct
context: approves exactly the batch quoted by the main session (NOTICE holder line, SECURITY.md, CONTRIBUTING.md, AGENTS.md wording) and nothing else

# Public state record (2026-12-03)

## What happened

The owner made the repository public themselves on 2026-12-03, after the checklist in
`docs/decisions/public-readiness-checklist-2026-12-03.md`. G7 is therefore decided PUBLIC by the owner's own act. Known,
accepted history exception: the owner's macOS username and one profane remark remain in old commits and were not
rewritten (the current tree is clean of both). No release, tag or binary distribution is authorised (`create_tag=false`).

## Observed facts (read-only, GitHub API)

Visibility PUBLIC; Actions disabled at the time (enabled later the same day by the owner, `github-settings-and-actions-2026-12-03.md`); 8 workflow runs in total; secret scanning, push protection and Dependabot security
updates disabled; the repository description still reads "(private working repo)" and topics are empty; GitHub has not yet
detected the licence.

## Changes approved and made here

1. NOTICE holder line is now "Copyright 2026 szTheory" (the public GitHub handle; no real name or email). Whether Apache-2.0
   is the right licence stays for the owner or counsel to confirm.
2. `SECURITY.md` added, pointing to GitHub private vulnerability reporting (no email or other contact detail). The owner
   must enable that setting in the repository's Security tab for the link to work.
3. `CONTRIBUTING.md` added: no outside contributions yet, no ROMs or copyrighted game data in issues or pull requests, no
   Code of Conduct.
4. `AGENTS.md` wording updated from "name stays internal-only" to the current fact: the owner chose the public repository
   name `szTheory/superfriendo`; G11 trademark clearance is still open (the owner's register searches are not done); code
   identifiers stay `xkq` per ADR 0001. The owner authorised editing AGENTS.md; the rest of its policy is unchanged.
5. ROADMAP Gate Register G7, README, PROJECT and STATE wording updated from "private" to the public state. Historical
   records of when the repository was private are untouched.

## Owner-only settings still to do (suggestions; nothing here was changed by the agent)

- Update the About text to: "A deterministic SNES/Super Famicom emulator core with evidence-tied claims. Model-level; not a
  playable emulator yet." and set topics: snes, emulator, c17, deterministic, testing.
- Enable private vulnerability reporting, secret scanning and push protection (free for public repositories).
- Keep Actions disabled, or restrict the workflow to `workflow_dispatch` before enabling any: fork pull requests can trigger
  the current push/pull_request workflow on a public repository. A workflow change needs a new G5 authority round.
- After a refresh, check that GitHub detects the Apache-2.0 LICENSE.
- G11 trademark searches and counsel review of the licence remain open and owner-owned.
