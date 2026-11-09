# Superfriendo bootstrap

Updated: 2026-11-09. This is a pre-GSD project seed for a new SNES/Super Famicom
emulator. The target directory already had `.planning/config.json`; it was
preserved. There was no project code, formal GSD project/requirements/roadmap/
state, or Git repository at review time.

## Read before kickoff

1. Root `AGENTS.md` — owner-approved standing project and workflow policy.
2. `.planning/bootstrap/PROJECT-SEED.md` — idea document for GSD new-project.
3. `.planning/bootstrap/EMULATOR-DNA.md` — cross-emulator lessons and SNES
   research references.
4. Current `.planning/config.json` — preserve useful settings and apply the
   automation choices below.

These bootstrap notes do not replace GSD's formal project artifacts. Do not
write the generated `PROJECT.md`, `REQUIREMENTS.md`, `ROADMAP.md` or `STATE.md`
until the GSD kickoff creates and validates them.

## Start the new project

In a fresh LLM session whose working directory is the Superfriendo repository,
run the installed GSD workflow with the seed as its idea document:

    $gsd-new-project --auto @.planning/bootstrap/PROJECT-SEED.md

Use the exact command syntax exposed by that session's installed GSD version if
it differs. The user asked to automate this kickoff and supplied this seed, so
use `--auto` and the configured research, plan-check and verification workflow.
Do not start `$gsd-plan-phase 1` or implementation after initialization; return
the generated project artifacts and next command for the owner to review.

## GSD configuration defaults

The existing config already enables committed planning docs, parallelization,
research, plan checks, verification, Nyquist validation and end-of-phase human
verification. It currently has `workflow.auto_advance=false`. The owner wants
routine GSD work to proceed autonomously, so set `workflow.auto_advance=true`
for this project. For any onboarding config questions, use these preferences
without asking the owner to repeat them:

- Standard phase granularity; split around independently verifiable outcomes.
- Parallelize independent plans; keep dependent work ordered.
- Commit planning docs.
- Research, plan-check, verifier, drift guard and Nyquist checks enabled.
- Adaptive model routing.
- `workflow.human_verify_mode=end-of-phase` to batch any necessary human
  judgment instead of interrupting each task.
- Include acceptance criteria, risks/dependencies and release criteria in PR
  summaries when supported; do not add generic stakeholder-approval sections.
- Enable auto-advance. Use ordinary checkpoints for reversible implementation
  choices; use blocking-human checkpoints for material owner choices, rights,
  external publication/qualification and other actions a human must authorize.

The owner wants the GSD session to use the supplied emulator lessons, and to
research only open decisions that might change the scope or recommendation.
Keep any unresolved license, public/private release or first hardware/profile
choice explicit. Do not treat an auto-generated requirement as validated merely
because GSD can proceed without another question.

## Scope of this handoff

The owner is the next actor. This is a setup pack; no Superfriendo implementation,
ROM, license choice, API commitment or release has been made. The GSD session
should complete project initialization, retain open questions as hypotheses,
summarize its decisions and stop before phase planning/execution.
