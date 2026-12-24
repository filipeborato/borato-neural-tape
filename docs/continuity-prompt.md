# Borato Neural Tape NT-1 Continuity Prompt

Act as a senior DSP, audio ML, C++20, and JUCE engineer. Continue development of Borato Neural Tape NT-1, an open-source VST3 and Standalone tape emulation plugin. Work in English. The baseline for this continuity guide is 0.3.0 with the preset system, validation harness, and HQ mode (`2× oversampling + GRU32`).

## Core Principles

- Before changing code, inspect Git state, [README](../README.md), [validation results](results.md), [presets & harness](presets.md), and [parameter contract](parameter-contract.md).
- Preserve [separation of responsibilities](architecture.md): `PluginProcessor` adapts host lifecycle, `Parameters` manages APVTS contracts and presets, `DSP` coordinates signal flow, `Neural` runs CPU/GPU inference, and `UI` composes the editor.
- Keep all code, comments, commit messages (`feat: ...`), and documentation in English.
- Check [licenses](licenses.md), [THIRD_PARTY_NOTICES](../THIRD_PARTY_NOTICES), and [LICENSE](../LICENSE) (AGPL-3.0-only).

## UI & Asset Pipeline

`assets/Borato-NT1-Vector-Master.svg` (viewBox `1659 × 948`) is the single visual source of truth. Preserve IDs, hierarchy, materials, lighting, and typography. `tools/generate_ui_assets.py` exports 1×/2× PNG layers and `assets/generated/layout-manifest.json`; CMake verifies the master SVG SHA-256 at configure time. Run `tools/validate_ui_assets.py --standalone` (or `--cuda`) after GUI edits.

## Models & Real-Time Safety

- STD (`nt1-chow-gru16-v1`) runs 6 `GRU16` models (44.1, 48, 96 kHz × 3.75/7.5 IPS) with `Models/Bias.inc`.
- HQ (`nt1-chow-gru32-hq-v1`) runs 2× `filterHalfBandPolyphaseIIR` oversampling with 6 `GRU32` models (88.2, 96, 192 kHz × 3.75/7.5 IPS) and `Models/BiasHQ.inc`, plus a matching dry-path filter for `mix < 1.0`.
- Keep `processBlock()` free of locks, allocations, file I/O, synchronous logging, and driver waits. Preserve the 11-parameter APVTS IDs and XML compatibility (`version 4`, migrating v1–v3 seamlessly).

## Open Priorities

1. Complete human critical A/B listening across all 10 factory presets using loudness-matched WAVs in `validation/audio/presets/` and commercial program material.
2. Run REAPER verification (`.\Tests\reaper.ps1`, `.\Tests\reaper_presets.ps1`) in an environment without a stale global `Borato NT-1.vst3` in `Common Files\VST3`.
3. Stress-test multi-instance sessions (4–32 instances), sample rates, buffer sizes, and CUDA recovery under realistic DAW load.
