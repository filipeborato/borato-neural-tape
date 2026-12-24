# Preset System, HQ Mode, and Validation Harness — Borato NT-1

> [!IMPORTANT]
> **Approval status distinction:**
> - **Functional validation** (compilation, UI, serialization, preset switching continuity, CPU/CUDA parity, 44.1/48/96 kHz execution, STD/HQ switching): **executed and passed** in the automated suites below.
> - **Technical / objective validation** (spectral response, THD/H2/H3, transient behavior, anti-aliasing, parameter ablation, and LUFS loudness compensation): **executed and measured** in `Tests/preset_harness.py` and `validation/presets/report.json`.
> - **Perceptual evaluation** (human critical A/B listening on real music and final aesthetic sign-off): **pending** for all 10 presets. Loudness-matched renders are stored in `validation/audio/presets/`.

## 1. Preset System Architecture

Preset management lives in [Presets.h](../Source/Parameters/Presets.h) and [Presets.cpp](../Source/Parameters/Presets.cpp), decoupled from `AudioEngine` and `Editor`.

- **Factory presets (10):** immutably compiled in `PresetManager::factoryPresets()` in official order: *Studio Master*, *Analog Glue*, *Warm Reel*, *Driven Tape*, *Vintage Console*, *Worn Tape*, *Dream Reel*, *Lo-Fi Archive*, *Parallel Tape*, and *Neutral Reference*.
- **User presets:** saved in `<userApplicationDataDirectory>/Borato Company/Borato NT-1/Presets/*.xml` as `<NT1Preset version="1" name="...">`. The constructor accepts an override directory for isolated testing. Empty names and factory name collisions are rejected.
- **Hardware and session isolation:** sound presets store and restore exclusively the 9 musical parameters (`inputDb`, `driveDb`, `bias`, `mix`, `outputDb`, `wow`, `flutter`, `hiss`, `tapeSpeed`). They never serialize or alter `backend` (`requestGpu`), `device`, `model`, `modelFamily`, `quality` (`STD`/`HQ`), or `bypass`.
- **HQ mode (`2× Oversampling + GRU32`):** alongside the 6 STD models (`nt1-chow-gru16-v1`, GRU16 at 1×), the plugin bundles 6 HQ models (`nt1-chow-gru32-hq-v1`, GRU32 trained at 88.2, 96, and 192 kHz with `Models/BiasHQ.inc`) run inside 2× `filterHalfBandPolyphaseIIR` oversampling (CPU and 32-thread CUDA warp kernel), with a phase-matched dry branch for `mix < 1.0` so `STD ↔ HQ` toggles cleanly without comb filtering or PDC jumps.
- **REAPER and legacy compatibility:** `Tape::getNumPrograms()` remains `1` to keep the 11-parameter VST3 contract intact. `Tape::getStateInformation()` writes `<NT1 version="6" ...>` (migrating v1–v3 states to `STD` and mirroring CHOWTape Bias from before v6) with an optional `preset` attribute when a preset is active. Legacy XML states (v1–v3) without `preset` restore identically via `param::migrate()` and `presets.syncFromState()`.
- **Real-time continuity:** `applyPreset()` updates parameters via `setValueNotifyingHost()` on the message thread. `AudioEngine` ramps targets over 20 ms and `CpuNeuralBackend` maintains both 3.75 and 7.5 IPS histories continuously to avoid clicks or state resets.

### UI Integration and Asset Pipeline

The selector is built into [Borato-NT1-Vector-Master.svg](../assets/Borato-NT1-Vector-Master.svg) in the top header (`x = 647.5..1121.5`, `y = 21.5..64.5`) between `NEURAL TAPE` and `NT-1`, preserving all existing IDs and matching the `CPU/GPU` housing style:

- `preset-bezel`: dark housing and display cavity inside `panel`.
- `preset-prev` / `preset-next`: `<` and `>` keycaps (`Key`) for sequential stepping.
- `preset-name` (`PresetBar::NameButton`): opens a styled `PopupMenu` listing *Factory Presets*, *User Presets*, *Save User Preset...*, and *Delete User Preset*.
- `preset-save`: `SAVE` keycap (`Key`) glowing amber when `PresetManager::isModified()` is true and opening an async `AlertWindow` to save user presets.
- Modified indicator: displays `<Name> *` in amber (`#ffb429`) whenever any of the 9 sound parameters diverges from the active preset snapshot.

The 0.2.0 MODEL display stores its choice separately. [Family comparisons](../validation/family-presets.json) use the existing dry mix at 48 kHz. On Akai, 3.75 IPS presets use the Scotch tape. Factory levels were matched on CHOWTape. On Akai they stay within 2.5 dB of the dry reference. The following original sound design and measurements describe CHOWTape.

## 2. Model Characterization (3.75 vs 7.5 IPS and DSP)

Measurements on the compiled VST3 guided all parameter choices:

1. **Intrinsic insertion loss and speed voicing (`bias = 0.50`, `drive = 0 dB`):**
   - **7.5 IPS:** deeper sub-bass extension (`40 Hz = -4.17 dB`, `150 Hz = -0.93 dB`, `1 kHz = -1.63 dB`, `15 kHz = -2.28 dB` on -18 dBFS RMS pink noise) and H2-dominant low-drive harmonics (`-39.3 dBc` vs H3 `-56.8 dBc` at 997 Hz, -12 dBFS).
   - **3.75 IPS:** characteristic low-mid head bump (`150 Hz = +0.79 dB`, ~2.5 dB hotter than 1 kHz), gentler top end (`15 kHz = -2.89 dB`), and steeper sub rolloff (`40 Hz = -6.57 dB`).
2. **Conditioned Bias response (`BiasResponse`):**
   - `bias < 0.50` progressively rolls off highs (`16 kHz = -4.79 dB` at `bias = 0.25`, 3.75 IPS) and raises odd-harmonic grit under drive; `bias = 0.00` drops 15 kHz by ~15 dB.
   - `bias > 0.50` (`0.65..0.75`) lifts 10–16 kHz relative to 1 kHz (`15 kHz = -1.69 dB` at `bias = 0.75`, 7.5 IPS), opening top-end air without dropping midrange level.
3. **Low-frequency phase rotation and transport delay:**
   - At 60 Hz, the neural path exhibits phase shift relative to dry (correlation `-0.049` at 3.75 IPS, `+0.206` at 7.5 IPS). `Parallel Tape` uses `7.5 IPS` to minimize sub-bass cancellation when blended at `mix = 0.42`.
   - Because `TapeTransport` adds variable sample delay whenever `wow > 0` or `flutter > 0`, presets with `mix < 1.0` (*Analog Glue* and *Parallel Tape*) keep `wow = 0` and `flutter = 0` to prevent unintended comb filtering.
4. **Noise scaling (`TapeNoise`):**
   - `hiss = 1.0` produces uniform white noise at `0.001` peak (-60 dBFS) and `-64.8 dBFS` RMS. Values from `0.02` to `0.14` yield subtle floors (`-98.8` to `-81.9 dBFS` RMS), while `0.42` and `0.85` deliver audible worn/lo-fi texture.

## 3. Factory Preset Parameters and Sonic Intent

| Preset | inputDb | driveDb | bias | mix | outputDb | wow | flutter | hiss | IPS | Sonic intent |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| **Studio Master** | +0.5 | +1.5 | 0.32 | 1.00 | +1.45 | 0.00 | 0.00 | 0.00 | 7.5 | Clean mastering polish, open top air (bias 0.68), subtle THD (~1.37%), zero modulation or hiss. |
| **Analog Glue** | +2.8 | +6.2 | 0.48 | 0.88 | -0.03 | 0.00 | 0.00 | 0.02 | 7.5 | Mix/drum bus cohesion with moderate crest reduction (-1.20 dB) and phase-clean parallel blend. |
| **Warm Reel** | +2.0 | +4.8 | 0.60 | 1.00 | -0.22 | 0.14 | 0.06 | 0.08 | 3.75 | Classic 3.75 IPS warmth exploiting the ~150 Hz head bump, softened highs, and gentle transport drift. |
| **Driven Tape** | +4.5 | +9.5 | 0.45 | 1.00 | -0.73 | 0.08 | 0.06 | 0.05 | 7.5 | Assertive saturation and heavy transient rounding (-3.84 dB drum crest, 8.30% THD, H3 -21.8 dBc). |
| **Vintage Console** | +1.5 | +3.2 | 0.26 | 1.00 | +0.70 | 0.00 | 0.00 | 0.03 | 7.5 | Console-to-tape punch with preserved brightness (bias 0.74), balanced harmonics (2.43% THD), locked transport. |
| **Worn Tape** | +1.5 | +7.0 | 0.70 | 1.00 | +0.42 | 0.46 | 0.34 | 0.42 | 3.75 | Aged reel-to-reel: dark tone (air -3.07 dB), clear pitch wobble, audible noise floor. |
| **Dream Reel** | +0.8 | +3.2 | 0.56 | 1.00 | +0.80 | 0.48 | 0.22 | 0.14 | 3.75 | Slow 0.4 Hz pitch drift (3.75 IPS) with warm tone at 100% wet for pads, synths, and piano without comb notches. |
| **Lo-Fi Archive** | +3.2 | +9.0 | 0.78 | 1.00 | -0.70 | 0.72 | 0.62 | 0.85 | 3.75 | Heavy archival/cassette degradation: steep HF rolloff (-3.44 dB), strong wobble, prominent hiss. |
| **Parallel Tape** | +5.5 | +10.5 | 0.42 | 0.42 | +0.18 | 0.00 | 0.00 | 0.00 | 7.5 | Heavy wet saturation blended at 42% beneath dry transients while keeping presence/air crisp (+0.31/+0.17 dB). |
| **Neutral Reference** | 0.0 | 0.0 | 0.50 | 1.00 | +1.80 | 0.00 | 0.00 | 0.00 | 7.5 | Pure 7.5 IPS neural baseline (bias 0.50, 100% wet) loudness-matched for fair A/B against bypass. |

## 4. Analysis Methodology

- **Authorized independent corpus:** [Tests/preset_corpus.py](../Tests/preset_corpus.py) synthesizes 6 deterministic stereo signals completely independent of `ML/teacher.py` training seeds (0–9, 100, 200): `voice` (glottal pulse train with 3 time-varying formants and sibilants), `drums` (kick, snare, hats, toms), `bass`, `synth` (detuned pad + arpeggio), `piano` (modal inharmonic synthesis), and `mix` (-18 dBFS RMS / -16.5 LUFS).
- **Objective checks ([Tests/preset_harness.py](../Tests/preset_harness.py)):**
  - **Loudness:** ITU-R BS.1770-4 K-weighted gated LUFS (`k_weighted_lufs`), verifying `|ΔLUFS(mix)| <= 0.35 dB` at 44.1, 48, and 96 kHz.
  - **Spectrum:** Welch PSD delta across 4 bands (`40–180 Hz`, `200–2000 Hz`, `2–6 kHz`, `6–16 kHz`) plus 1/3-octave smoothed pink-noise transfer.
  - **Harmonics:** 997 Hz sine at -12 dBFS (isolated without modulation plus full-preset THD+N).
  - **Transients:** peak, RMS, and crest-factor delta (`ΔCrest`) on `drums`.
  - **Parameter ablation:** each non-neutral parameter in each preset is individually reset to neutral to verify measurable audio impact (`RMS diff > 1e-4` for `outputDb` fine trim, `> 5e-4` for macro controls, `> 1e-4` on sine for `wow`/`flutter`, `> 1e-6` on silence for `hiss`).
  - **Loudness-matched A/B renders:** 24-bit PCM WAVs in `validation/audio/presets/` gain-matched to dry LUFS (`|residual| < 0.05 dB`).

## 5. Quantitative Results (48 kHz unless noted)

![Preset quantitative summary](../validation/presets/summary.png)

| Preset | ΔLUFS (44.1 / 48 / 96 kHz) | THD % | H2 / H3 (dBc) | Drum ΔCrest | Mix Bands (Low / Mid / Pres / Air dB) | CPU/CUDA det. diff |
|---|---:|---:|---:|---:|---:|---:|
| **Studio Master** | +0.209 / +0.005 / -0.032 | 1.37% | -40.5 / -40.5 | -0.28 dB | -0.55 / +0.44 / -0.20 / -0.28 | 0.00 |
| **Analog Glue** | +0.053 / -0.005 / +0.073 | 3.15% | -46.4 / -30.2 | -1.20 dB | -0.71 / +0.54 / -0.34 / -0.56 | 0.00 |
| **Warm Reel** | +0.032 / -0.004 / +0.070 | 1.04% | -43.5 / -42.6 | -1.38 dB | -0.65 / +0.66 / -1.20 / -2.85 | 0.00 |
| **Driven Tape** | -0.094 / +0.007 / +0.222 | 8.30% | -54.4 / -21.8 | -3.84 dB | -0.19 / +0.50 / -0.58 / -2.14 | 0.00 |
| **Vintage Console** | +0.109 / -0.008 / -0.006 | 2.43% | -43.4 / -32.7 | -0.82 dB | -0.43 / +0.30 / -0.24 / -0.29 | 0.00 |
| **Worn Tape** | +0.022 / -0.001 / +0.033 | 1.01% | -44.5 / -46.0 | -2.02 dB | -0.66 / +0.71 / -1.36 / -3.07 | 0.00 |
| **Dream Reel** | +0.043 / -0.008 / +0.107 | 0.81% | -43.7 / -46.5 | -1.17 dB | -0.69 / +0.64 / -1.10 / -2.57 | 0.00 |
| **Lo-Fi Archive** | -0.050 / +0.007 / -0.038 | 2.73% | -50.1 / -32.2 | -2.70 dB | -0.72 / +0.85 / -1.46 / -3.44 | 0.00 |
| **Parallel Tape** | -0.012 / -0.014 / +0.109 | 5.03% | -61.5 / -26.2 | -1.50 dB | -1.29 / +0.69 / +0.31 / +0.17 | 0.00 |
| **Neutral Reference** | +0.266 / +0.003 / -0.036 | 1.11% | -39.3 / -56.8 | +0.07 dB | -0.61 / +0.57 / -0.39 / -0.59 | 0.00 |

Full per-source (`voice`, `drums`, `bass`, `synth`, `piano`, `mix`) and ablation metrics are saved in [validation/presets/report.json](../validation/presets/report.json).

### Executed Test Suites

| Suite / Command | Scope | Observed Result |
|---|---|---|
| `ctest --test-dir build/cpu -C Release` | `ShippedModels` (24 models: 12 STD GRU16 + 12 HQ GRU32), `NT1Standalone` (`presetSystem()`, HQ invariance, `STD ↔ HQ` toggle, `PresetBar` interaction) | 2/2 passed |
| `ctest --preset release` (CUDA) | `ShippedModels`, `NeuralEquivalence`, `NT1Standalone` (`Pipeline.cpp` CUDA jobs across all 10 STD presets and HQ at 44.1/48/96 kHz, max error `2.00 × 10⁻⁶`), `CudaCheck` (STD + HQ) | 4/4 passed |
| `tools/validate_ui_assets.py --cuda` | 1×/2× asset compositing and JUCE captures vs `master` after preset selector & HQ button activation | Passed (`standalone-1x` MAE `0.1553/255`, `standalone-2x` MAE `0.1396/255`) |
| `Tests/test_controls.py` (CPU & CUDA) | VST3 parameter contract and Bias calibration at 44.1, 48, and 96 kHz | Passed |
| `Tests/test_alignment.py` | Dataset temporal alignment | Passed |
| `Tests/preset_harness.py` | Spectrum, harmonics, transients, HQ anti-aliasing (`9973 Hz`: `-28.13 → -108.98 dBc`; `11497 Hz`: `-34.20 → -113.11 dBc`), LUFS across 6 sources (STD & HQ within `±0.25 dB`), ablation, switching continuity (`max_step <= 0.0853`), `raw_state` roundtrip, CPU/CUDA parity (`0.00` STD & HQ), 44.1/48/96 kHz | Passed for all 10 presets |
| `Tests/reaper_presets.ps1` / `Tests/reaper.ps1` | `.RPP` save/restore in REAPER 7.86 | **Historical v0.1.0 blocker** by a pre-existing global installation `C:\Program Files\Common Files\VST3\Borato NT-1.vst3` (`2026-12-23 20:00`), which REAPER prioritizes over the build folder (`validation/reaper.txt` reported `binary outside build`). APVTS/XML restore was verified in C++ (`Tests/Processing.cpp`) and via Pedalboard VST3. |

## 6. Limitations and Presets Pending Human Listening

1. **Human perceptual evaluation pending (all 10 presets):** no preset should be considered musically approved without critical listening on reference monitors/headphones comparing `validation/audio/presets/dry_*.wav` vs `*_ab.wav` and commercial recordings.
   - Priority focus during listening: **Driven Tape** and **Parallel Tape** (H3 aggressiveness on sharp transients), **Worn Tape**, **Dream Reel**, and **Lo-Fi Archive** (naturalness of wow/flutter and hiss on sustained piano/vocals), **Warm Reel** (150 Hz bump weight on dense bass), and **Studio Master / Vintage Console / Analog Glue / Neutral Reference** (subtlety vs transparency on full mixes).
2. **Synthetic corpus:** `Tests/preset_corpus.py` signals are synthesized for reproducibility and license independence and do not replace acoustic multi-mic recordings.
3. **LFO/PRNG phase offset between CPU (0 PDC) and CUDA (512–1408 PDC):** CUDA's PDC warmup advances `TapeTransport` and `TapeNoise` by `latency` samples relative to CPU-only builds. Average spectrum (`< 0.15 dB`), loudness (`< 0.05 dB`), and deterministic paths (`0.00`) remain identical.
4. **HQ CPU cost at 96 kHz:** at 48 kHz (256 stereo samples), HQ mode (`GRU32` at 96 kHz + safety path) averages `~2.29 ms` (5.33 ms deadline, 0 misses). At **96 kHz** (`GRU32` at 192 kHz) with short 256-sample blocks (`2.67 ms` deadline), mean block time was `3.01 ms` (21 deadline misses in 40 callbacks in `validation/pipeline.csv`). Use `>= 512`-sample buffers or `STD` mode for real-time 96 kHz operation.
5. **REAPER verification** uses an isolated settings directory, checks the loaded binary path and rejects a mismatched version.
