# NT-1 Local Validation Results

## 0.2.0 local evaluation

The [matrix](../validation/model-matrix.csv) records all available packs and missing combinations. The [physical comparison](neural-models.md) and [switching benchmark](realtime-safety.md) use different tests. All 18 pack vectors passed the 5e-5 threshold with maximum error 7.90e-6. The CPU VST3 matched the saved 0.1.0 binary sample-for-sample at center Bias, both speeds, both quality tiers and all three host rates. The 48 kHz REAPER 7.86 CPU Akai project was loaded from a v5 fixture, saved, reopened and rendered. Its output differed from the separate Pedalboard instance by at most 5.96e-8. A separate scripted session clicked the LED menu while an isolated REAPER instance looped audio with its master send off. The project saved before the click held `virtual-tape` and the one saved after held `akai-4000d`, with playback uninterrupted. This is automated state and render verification. Human audition remains open.

Click the LED above IPS. Compare [CHOWTape](../validation/standalone@1x.png) and [Akai](../validation/akai@1x.png). Local loudness-matched WAVs are under build/v02/listening. [Preset results](../validation/family-presets.json) separate dry fallback from processed comparisons. Evaluate fidelity to aligned captures, blind discrimination and preference separately. No perceptual results have been collected.

## 0.1.0 historical baseline

CMake tests passed on both Windows x64 builds (`build/cpu` 2/2, `build` CUDA 4/4) on Windows 11 Pro, Ryzen 7 5700X, RTX 4060 8 GB, driver 621.14. Linux and macOS remain untested. See [presets.md](presets.md) for the preset validation harness and HQ anti-aliasing / loudness metrics.

## Audio

In the baseline [REAPER 7.86 log](../validation/reaper.txt), NT-1 appeared at index 0 with 11 JUCE parameters, rendering [reaper.wav](../validation/audio/reaper.wav) (480,000 stereo frames at 48 kHz, Mix 1, CPU, 7.5 IPS, PDC 0 on CPU / 1,408 on CUDA) with max difference `5.96 × 10⁻⁸` against Pedalboard and peak `0.4291`. The 0.2.0 runs use an isolated configuration and check the loaded VST3 path.

The [test program](../validation/audio/dry.wav) combines sine ramp, logarithmic sweep, pink noise, synth/bass/percussion phrase, and synthesized hits. Reference pairs [source.wav](../validation/audio/source.wav), [teacher.wav](../validation/audio/teacher.wav), and [prediction.wav](../validation/audio/prediction.wav) use the same post-generation scaling.

| Hz | IPS | Continuous ESR | THD dB | IM3 dBc | Folded H3 dBc |
|---:|---:|---:|---:|---:|---:|
| 48000 | 7.5 | 0.0674 | -35.2 | -53.6 | -33.8 |
| 48000 | 3.75 | 0.0338 | -35.8 | -44.2 | -34.7 |
| 44100 | 7.5 | 0.0581 | -34.6 | -44.5 | -33.6 |
| 44100 | 3.75 | 0.0463 | -34.8 | -46.5 | -31.9 |
| 96000 | 7.5 | 0.0954 | -35.8 | -45.3 | -37.5 |
| 96000 | 3.75 | 0.0628 | -36.7 | -42.3 | -38.6 |

Raw data in [metrics.json](../validation/audio/metrics.json). THD measures harmonics 2–20 of 997 Hz at amplitude 0.5; IM3 measures 700 Hz for 1,000 + 1,300 Hz excitation; Folded H3 probes `0.17 × Fs - 3 Hz` aliasing (STD 1×). With **HQ mode** (`2×` polyphase IIR oversampling + `GRU32`), audible-band folded H3 at 48 kHz drops from `-28.13 dBc` to `-108.98 dBc` (`9973 Hz`, `drive +6 dB`) and from `-34.20 dBc` to `-113.11 dBc` (`11497 Hz`).

![Audio analysis](../validation/audio/analysis.png)

## Performance

- [CPU-only](../validation/cpu-only.csv), [CPU inside CUDA build](../validation/cpu.csv), and [real-time callback review](realtime-safety.md).
- [Parity of all 12 shipped models](../validation/shipped.csv) within `5 × 10⁻⁵` of PyTorch (`GRU16` STD and `GRU32` HQ). [Candidates](../validation/neural.csv) and [loss probes](../validation/loss-probes.csv).
- `/arch:AVX2` ([avx2.csv](../validation/avx2.csv)) showed no consistent advantage over standard x64 SSE2 on 256 stereo samples.
- [GPU execution and limits](gpu-backends.md). Measured impulse delay matches reported PDC.

## Control & UI Verification

| Earlier Defect | Resolution & Verification |
|---|---|
| Bias locked in editor, excluded from automation/DSP, always reset to center | [Conditioned regression](training.md#bias-calibration), 20 ms ramp, XML state recall, and [VST3 vs Python check](../Tests/test_controls.py). Center position matches previous audio sample-for-sample across all 6 STD profiles. |
| GPU click after `prepareToPlay` saved preference with zero GPU jobs | Live worker switching; [two round-trip cycles](../validation/switch.txt) in Standalone (48 kHz, 256 block, 640 PDC) and [GPU capture](../validation/gpu.png). |
| Queue dropped pending result count when slot was busy | Every batch after prime is consumed or counted as underrun ([Pipeline.cpp](../Tests/Pipeline.cpp)), with invalid-device fallback and recovery, plus HQ 2× CUDA parity. |
| Legacy tests bypassed UI hit testing and accepted disabled Bias | [JUCE mouse events](../Tests/Interaction.h) verifying component hit targets, [32 knob drags](../validation/gestures.csv), host write-back, Power, IPS, STD/HQ toggle, presets bar, and [knob rotation capture](../validation/automation.png). |

## Panel

Rendered [SVG master](../validation/master@1x.png) vs JUCE captures ([1×](../validation/standalone@1x.png), [2×](../validation/standalone@2x.png)): MAE `0.1553/255` (1×) and `0.1396/255` (2×) in CUDA build (`0.2021` and `0.1860` in CPU build). See [idle](../validation/idle.png), [signal](../validation/signal.png), [bypass](../validation/bypass.png), and [resized](../validation/resized.png).

## Repeat Measurements

~~~powershell
build/ml/Scripts/python ML/analyse.py
.\Tests\review.ps1 -Python build/ml/Scripts/python.exe
.\Tests\review.ps1 -Cuda -Python build/ml/Scripts/python.exe
python tools/benchmark.py
~~~

No human listening, long hardware-interface session, commercial music test, or cross-DAW sweep has been completed yet.
