# Issue tracker: Local Markdown under `docs/`

This repo follows a custom local-markdown convention inside `docs/` instead of GitHub Issues or `.scratch/`.

## Conventions

- **Specs:** versioned directly at `docs/<feature>-spec.md` (e.g., `docs/gpu-offload-spec.md`, `docs/akai-parity-spec.md`, `docs/wow-flutter-spec.md`, `docs/cuda-cross-platform-release-spec.md`).
- **Implementation tickets:** one file per ticket at `docs/tickets/<feature-slug>/<NN>-<slug>.md`, numbered from `01` in dependency order (blockers first), never a single combined file.
- **Engineering / release logs:** `docs/v<version>-progress.md` (e.g., `docs/v0.2.0-progress.md`).
- **Triage / completion state:** recorded as a `**Status:** <label>` line near the top of each ticket file using the five triage roles in `docs/agents/triage-labels.md`, or `done` once all acceptance criteria are verified and completed.
- **Comments and updates:** appended at the bottom of the ticket file under a `## Comments` heading.

## When a skill says "publish to the issue tracker"

- For specs (`/to-spec`): write or update `docs/<feature>-spec.md`.
- For tickets (`/to-tickets`): create one file per ticket under `docs/tickets/<feature-slug>/<NN>-<slug>.md` (creating the directory if needed).

## When a skill says "fetch the relevant ticket"

Read the file at the referenced path under `docs/` or `docs/tickets/`. The user will normally pass the path or ticket number directly.

## Wayfinding operations

Used by `/wayfinder`. The **map** is a file with one **child** file per ticket.

- **Map:** `docs/tickets/<effort>/map.md` (the Notes / Decisions-so-far / Fog body).
- **Child ticket:** `docs/tickets/<effort>/<NN>-<slug>.md`, numbered from `01`, with the question in the body. A `Type:` line records the ticket type (`research`/`prototype`/`grilling`/`task`); a `Status:` line records `claimed`/`resolved`.
- **Blocking:** a `Blocked by: NN, NN` line near the top. A ticket is unblocked when every file it lists is `resolved`.
- **Frontier:** scan `docs/tickets/<effort>/` for ticket files that are open, unblocked, and unclaimed; first by number wins.
- **Claim:** set `Status: claimed` and save before any work.
- **Resolve:** append the answer under an `## Answer` heading, set `Status: resolved`, then add a context pointer (gist + link) under the `## Decisions so far` heading in `map.md`.
