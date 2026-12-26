# Domain Docs

How the engineering skills should consume this repo's domain documentation when exploring the codebase.

## Layout

Single-context repo (`borato-neural-tape`).

## Before exploring, read these

- **`GLOSSARY.md`** at the repo root (if present).
- **`docs/adr/`** (if present): read ADRs that touch the area you're about to work in.
- **Existing project docs in `docs/`**: this repo keeps specs and design references directly in `docs/` (such as `architecture.md`, `parameter-contract.md`, `gpu-backends.md`, `realtime-safety.md`, `neural-models.md`, `presets.md`, and `*-spec.md`). Read the docs relevant to the area you're touching before making changes.

If `GLOSSARY.md` or `docs/adr/` don't exist yet, **proceed silently**. Don't flag their absence; don't suggest creating them upfront. The `/domain-modeling` skill creates them lazily when terms or decisions actually get resolved.

## Use the project's vocabulary

When your output names a domain concept (in a ticket title, a refactor proposal, a hypothesis, a test name), use the term as defined in `GLOSSARY.md` and the existing `docs/` specifications. Don't drift to synonyms the project explicitly avoids.

## Flag conflicts

If your output contradicts an existing ADR or approved spec in `docs/`, surface it explicitly rather than silently overriding.
