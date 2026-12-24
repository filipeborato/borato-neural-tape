# Architecture and Delivery Criteria

Prototype 0.1 combined DSP processing, smoothing, metering, and parameter handling inside `Tape`, while `Editor` mixed decompression, drawing, and automation bindings, and tests were included at the end of implementation. The visual design and SVG were preserved and refactored into focused modules.

1. `Tape` (`PluginProcessor`) adapts the JUCE lifecycle, buses, and XML state. The APVTS contract uses versioned stable IDs with legacy migration. Automatic DAW automation re-linking is not guaranteed when legacy IDs change.
2. `Editor` receives parameters, session preferences, and atomic telemetry. `Artwork` loads shared image resources. `Editor` manages layout, attachments, and 30 Hz UI updates. Tests live outside production UI paths.
3. `AudioEngine` combines input gain, compensated drive, per-channel causal GRU (16-unit 1× in STD, 32-unit 2× oversampled in HQ), calibrated Bias correction per profile, fractional-delay transport, noise, dry/wet mix, and output gain. `Controls.h` maps each target directly to the smoothed fields. Each model operates only at its trained sample rate. `prepare` and `reset` follow separate contracts.
4. Research started by reproducing `RNN.predict` on WAVs and comparing against published outputs, keeping research checkpoints separate from shipped weights. Independent training pairs were generated from CHOWTape without modulation or noise. Width and loss ablations preceded production export. No Akai equivalence is claimed.
5. `INeuralBackend` encapsulates preparation, reset, inference, latency, capabilities, and status. CPU inference is accepted only after PyTorch parity, partition invariance, stereo isolation, silence stability, PDC, automation, and per-block timing checks. CUDA is benchmarked independently before attaching the async queue. User preference never proves GPU execution.
6. Builds are accepted only after compilation, 1×/2× visual captures, host rendering, and verifiable metrics. Real-time deadline misses and human listening are audited before production recommendation.

## Current Responsibilities

| Layer | Responsibility | Verification |
|---|---|---|
| `PluginProcessor` | Adapt buses, XML state, host bypass, and PDC | `Tests/Processing.cpp`, `Tests/reaper.lua` |
| `Parameters` | Define layout, migrate legacy versions, snapshot values, manage factory/user presets | `Tests/Processing.cpp`, `Tests/preset_harness.py` |
| `DSP` | Smooth targets, oversample in HQ, run transport, noise, mix, and levels | `Tests/Processing.cpp`, `ML/analyse.py`, `Tests/preset_harness.py` |
| `Neural` | Load validated weights, maintain per-channel/per-profile state, coordinate CPU and optional GPU batches | `Tests/Neural.cpp`, `Tests/Cuda.cpp`, `Tests/Pipeline.cpp` |
| `PluginEditor` & `UI` | Compose layered panel, meters, preset selector, and named controls | `Tests/Validation.cpp`, `Tests/Interaction.h`, `tools/validate_ui_assets.py` |
| `ML` | Generate pairs, validate alignments, train models, export weights and test vectors | `Tests/test_alignment.py`, `validation/` |

CPU inference implements the causal per-sample contract. The GPU path processes 128-host-frame batches (256 oversampled frames in HQ) via an asynchronous `GpuPipeline` adapter, which owns delay and recovery policies. Synchronous driver calls per sample would violate the audio callback budget. There is no dynamic plugin/JSON model loader; shipped weights are validated by SHA-256 at configure time and by byte size in `prepare`.

The visual layout preserves the four knob layers. `Artwork` and `Panel` centralize asset access, `PanelButtons` binds buttons without numeric indices, and `PresetBar` manages header preset navigation and user preset saving. Tests compile into separate test units and can be excluded with `-DBUILD_TESTING=OFF`.

## 0.2.0 model selection

The upper LED is a focusable JUCE Button. The editor reads atomic telemetry and submits a Family preference through Tape. The processor owns XML v5 and host dirty notifications. CpuNeuralBackend resolves the family, quality, internal rate and speed against embedded filenames during prepare. CMake checks the metadata, weight hashes and parity vector hashes. CPU preparation also rejects non-finite weights and computes a resting state per profile.

The audio thread keeps independent model and channel histories. The first block takes the restored preference directly. During playback the incoming family follows 256 live frames before a 20 ms linear interpolation. If the requested profile is missing, the outgoing family is held until the dry fade completes. A reversal during a fade changes the target from the current value. CHOW runs both speeds and its own Bias response. Akai has its own modelled Bias correction (`AkaiBias`), applied after its prediction. Shared oversampling, transport, drive compensation, hiss, output, bypass and dry mixing each run once. The delay ring carries the fade, dry fallback and quality with its audio. No dynamic model loader is needed.
