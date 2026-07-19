# OpenFallout — development conventions

This is a fork of OpenMW (github.com/dimitry-lzs/openmw, upstream
github.com/OpenMW/openmw) whose goal is a fully playable Fallout: New Vegas.
Progress tracker and roadmap: `docs/openfallout/ROADMAP.md`.

## Branch and remote policy

- Feature work happens on feature branches (currently `feature/bhk-collision`).
- **Never push or touch any remote without an explicit user instruction for
  that specific push.** `origin` is the user's fork; `upstream` is OpenMW —
  never push to upstream.
- Merges to `main`/`master` happen only after the joint review below, and
  always include the feature's report and a `ROADMAP.md` update in the same
  merge, so main carries a complete map of what was added and how.

## Per-feature workflow

1. Design spec → user approval → implementation plan (workspace `docs/specs/`
   and `docs/plans/`, outside the repo).
2. TDD implementation: `components-tests` suites stay green at every step;
   new parsers/logic get unit tests including edge cases (truncation, corrupt
   headers, empty/degenerate inputs).
3. In-engine verification with screenshots.
4. **End-of-task report, BEFORE committing**, at
   `docs/openfallout/reports/<feature_name>/<feature_name>.md` with the
   screenshots copied into that directory and embedded via relative links.
   Format — short bullet sections:
   - what was missing (the gap this feature closes)
   - how we implemented it (files/approach)
   - how we tested it (unit tests + in-engine verification)
   - measured performance (creation-time vs per-frame cost, before/after
     numbers when anything was optimised)
   - screenshots, with before/after and vanilla-reference comparison where
     available
   - known remaining deltas / follow-ups
5. The user reads the report and either requests adjustments or approves.
   Only then commit.
6. **Review before merge**: Claude performs a full review pass (correctness,
   template/instance safety, measured performance, code quality, test
   coverage) and records the outcome in the report. Merge to main only when
   the user and the review both agree the feature is ready — then update
   `ROADMAP.md` percentages in the same merge.

## Code conventions

- Follow upstream OpenMW style (clang-format config in repo, `m`-prefixed
  members, components/apps layering); features get a `CHANGELOG.md` line.
- Never mutate cached templates (SceneManager templates, shared drawables,
  shared arrays/statesets) — always operate on per-instance copies.
- Root-cause with evidence (binary dumps of game assets, ESM record scans)
  before fixing; no speculative fixes.
