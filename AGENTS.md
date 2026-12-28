# Borato Neural Tape NT-1

## Git workflow

Never commit directly to `main`. Commit work on `release` (or a feature branch) and open a pull request into `main`.

## Agent skills

### Issue tracker

Local markdown under `docs/` (`docs/<feature>-spec.md` for specs, `docs/tickets/<feature-slug>/<NN>-<slug>.md` for tickets, `docs/v<version>-progress.md` for engineering logs). See `docs/agents/issue-tracker.md`.

### Triage labels

Default five canonical roles (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context repo (`borato-neural-tape`), combining `docs/` specs/design references with lazy `GLOSSARY.md` and `docs/adr/`. See `docs/agents/domain.md`.
