status: confirmed
decision: public-readiness-batch-a-d
owner_reply_date: 2026-12-03
owner_reply: "okay i renamed it to https://github.com/szTheory/superfriendo btw just now" and, replying to the A-D batch quoted by the main session, "follow ur recs"
owner_reply_attribution: owner-direct
context: under docs/decisions/approval-rule-and-phase10-12-2026-12-02.md "follow ur recs" approves exactly the quoted recommendations A-D and nothing else

# Public-readiness batch A-D (2026-12-03)

The owner's two statements above approve exactly the four items below. Nothing else is approved. The repository is
still PRIVATE, Actions are still disabled, no tag exists (`create_tag=false`), and this record changes no GitHub setting.

## A. Scrub the current tree of the owner's macOS username

- Every absolute `/Users/<owner>/...` path in tracked files (89 files: `.planning/`, `.claude/CLAUDE.md`, one decision record,
  two libfuturo proof scripts) became `~/...`; scratch-directory names that embed the username in hyphenated form
  (`-Users-<owner>-projects-...`) became `-Users-USER-projects-...`. Meaning is kept: these were examples, evidence
  command lines and read-only references.
- `scripts/libfuturo-adapter-proof.sh` and `scripts/libfuturo-spike.sh` now default `LF` to `${LF:-$HOME/projects/libfuturo}`
  (same default on the owner's machine, overridable, and the existing `--libfuturo` flag still wins).
- `docs/decisions/lfu01-scoped-acceptance-2026-12-02.md`: the `owner_reply:` line is a neutral paraphrase marked as such
  ("owner reply, paraphrased: accepted the recommendation"); the verbatim reply is withheld for publication hygiene. Its
  meaning (approval of that one recommendation) is unchanged. The other decision records quote owner replies that are
  neither profane nor personal and stay verbatim.
- Hash-bound files were checked first. No fixture, vendored vector, LICENSE or claim-covered file carried the username. No
  recorded sha256 covers any edited file (the `source_tree_sha256` binding is recomputed per run, and the hosted-candidate
  delta rule already allows `.planning/` and `checks/ci-workflow.sh` to differ). The two red-evidence JSON files and
  `02-09-tdd-red.json` record command lines, not hashed bytes.
- Documented exceptions: none left in the current tree. `git grep` for the username (path forms, the word, `jon@`-style
  local-parts) is empty; the only emails in the tree are `noreply` and `*@example.invalid` placeholders and the Homebrew
  `llvm@21.rb` file name. The GitHub handle `szTheory` is fine and stays.

## B. No history rewrite

Git history is NOT rewritten. The macOS username therefore stays visible in old commits (in the same 89 files and in
the profane owner quote that was paraphrased in the current tree).

Why this is accepted: commit hashes are load-bearing. G5 binds `source_commit` and `local_qualified_commit`; owner approval
records, consumed run windows and the four GitHub Actions run records name commits; identity records and verifier briefs
cite hashes. A rewrite would invalidate those bindings and the evidence chain, and would need a fresh approval round for
each. The exposure is a local username and one informal remark, not a credential, and every commit identity is the
`szTheory` noreply address.

Alternative not chosen: publish a fresh squashed history (an orphan commit of the current tree, with the old history kept
only locally). It removes the username and the remark from anything public, but it destroys per-commit provenance and
every hash binding above, and the private repository already holds the full history. If the owner later wants a clean
public history, that is a separate owner decision made when going public; it is the cleanest route and loses nothing that
cannot be kept in the private copy.

## C. Repository name pins

- The owner renamed the private repository to `szTheory/superfriendo` (owner-performed, same repository, same visibility,
  same scope). Local `origin` already points at the new name.
- `checks/ci-workflow.sh`: the two `repository=` authority pins and the wrong-value control now use
  `szTheory/superfriendo`. `docs/decisions/G5-hosting.md` carries a dated fifth amendment (2026-12-03) and its single
  `repository=` machine line follows the rename, with `repository_previous_name=szTheory/xkq`; all older text that names
  `szTheory/xkq` is kept as the record of what was true then (GitHub redirects the old name). `docs/checks.md` and
  `docs/milestone-1-close.md` say so too. `.github/workflows/required.yml` does not contain the repository name and is
  unchanged (its `workflow_sha256` binding holds).
- The `xkq` identifier prefix and the `xkq/local` tap name stay (ADR 0001).
- `checks/check-names.sh`: the working name may now appear in tracked files outside the prose paths only in the exact form
  `szTheory/superfriendo` (bounded on both sides; `.git`, a trailing `.` or `/` are fine). Every other occurrence still
  raises `names.brand-leak`, including `szTheory/superfriendo-x`, `xszTheory/superfriendo`, another owner, and the bare
  name. `check-names.sh --control` now also runs a brand control over five leak shapes and one allowed shape and
  refuses with `names.control-misfire` if the allowance is broader or narrower than that; a mutant that breaks the
  boundary makes the control fail. The workflow-title allowance is unchanged.
- **D2 is overridden in part by the owner's rename.** D2 (owner-packet-batch-2026-12-03.md) kept "Superfriendo"
  internal-only and the repository name was "not recommended" to change before G11. The owner chose the name for the
  repository deliberately, so the working name is now public-shaped in the repository name even though the repository is
  private. This is the owner's decision and is recorded as such. It does NOT clear the name: the USPTO, EUIPO
  (TMview) and WIPO (Global Brand Database) searches remain the owner's to do, and G11 clearance is still open.
  The "not affiliated with or endorsed by Nintendo" notice stays in README and NOTICE. `AGENTS.md` still says the name
  stays internal-only; it was not edited (owner-approved standing policy), and the owner may want to update that sentence.

## D. Public-readiness checklist

See `docs/decisions/public-readiness-checklist-2026-12-03.md`.

## What this does NOT authorise

No public visibility, no tag or release, no push by the implementing agent, no Actions change or hosted run, no
G6 sibling-repo write, no resolution of G6 or G11, no change to the licence choice.
