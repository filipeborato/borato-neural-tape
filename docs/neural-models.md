# Neural Inference and Evidence

## Partial Reproduction

[Mikkonen, Wright, Moliner, and Välimäki, DAFx 2023](https://arxiv.org/abs/2305.16862) separate stateful nonlinearity, time-varying delay trajectory, and noise. The [reference repository](https://github.com/01tot10/neural-tape-modeling/tree/228b6e366d0d895e7562a3035fdbd5ff816c442f) uses a unidirectional GRU with scalar input, 64 hidden states, and a linear output projection without skip connection in the examined experiments. Hysteresis is inferred from excitation history; an input-output loop alone can also stem from phase lag and does not by itself prove physical magnetization.

Supervised training uses an initial context window and truncated backpropagation through time (1,024 samples each in the RNN script), Adam (initial LR 0.001, batch size 32, plateau decay), and ESR/DCPreESR losses alongside adversarial/LogSpec checkpoints. Separate diffusion models generate delay trajectories and noise.

Local reproduction ran original `RNN.predict` (`DCPreESR`) on repository WAVs under PyTorch CPU 2.8.0 (1,024 initial zeros, 2,048-sample blocks), recorded in [reproduction.json](../validation/reproduction.json):

| Trial | Reference | Correlation | Raw ESR |
|---|---|---:|---:|
| EXP1A, 5 WAVs | CHOWTape Supervised-I | 0.949…1.000 | 0.089…0.452 |
| EXP2, 5 WAVs | Akai Supervised 1 with delay & noise | -0.189…0.002 | 2.071…2.370 |

Comparisons cover common prefixes from sample zero (EXP2 published predictions also differ in length). The full diffusion generator, perceptual tests, and paper tables were not reproduced.

## Custom Model Selection

While [RTNeural](https://github.com/jatinchowdhury18/RTNeural) supports general static GRUs, NT-1 uses fixed-size C++ matrices verified against PyTorch reference vectors. Separating training, serialized weights, and per-instance state follows the principles of [NAM](https://github.com/sdatkinson/neural-amp-modeler) and [Core](https://github.com/sdatkinson/NeuralAmpModelerCore), without loading `.nam` files.

An initial ablation (single seed, 300 steps, 48 kHz, 7.5 IPS, ESR loss) measured a stereo GRU on 256 samples ([microbenchmark](../validation/neural.csv), [loaded run](../validation/neural-loaded.csv)):

| States | Parameters | Test ESR | p50 µs | p99 µs |
|---:|---:|---:|---:|---:|
| 16 | 929 | 0.0606 | 209 | 232 |
| 32 | 3,393 | 0.0532 | 435 | 450 |
| 64 | 12,929 | 0.0539 | 1,128 | 1,232 |
| 128 | 50,433 | 0.0589 | 3,243 | 3,397 |

Loss comparison on 16 states (ranked by validation `ESR + 0.02 × MR-STFT`) selected MAE (0.0253) over ESR (0.0288), MSE (0.0290), spectral convergence (0.0313), combined (0.0331), and standalone MR-STFT (0.1479). [Independent probes](../validation/loss-probes.csv) log phase, H3, compression, attack, and 50 Hz loop area.

NT-1 ships **two** validated model tiers:
- **STD (`GRU16`, 1×):** 6 models for 44.1, 48, and 96 kHz at 3.75 and 7.5 IPS.
- **HQ (`GRU32`, 2× oversampled):** 6 models for 88.2, 96, and 192 kHz at 3.75 and 7.5 IPS, trained with MAE (3,000 steps / context 256 at 88.2 kHz; 4,000 steps / context 384 at 96 kHz; 4,000 steps / context 512 at 192 kHz), achieving lower test ESR (`0.0416–0.0440` at 88.2 kHz, `0.0821–0.0942` at 96/192 kHz) and mapping 1:1 to a 32-thread CUDA warp.

## Binary Contract

Manifests in `Models/Manifest/` identify profiles, version, binary SHA-256, rate, normalization, channels, and provenance. CMake validates each pair and embeds little-endian float32 weights in order: input matrix, transposed recurrent matrix, two biases, linear projection, and final bias (PyTorch `r, z, n` gate order). CPU uses rational Padé `tanh` and SSE2 accumulation on x64. Reference vectors in `Tests/Vectors/` cover silence, impulse, sine, and noise (`max_error < 5 × 10⁻⁵`).

Runtime computes the resting DC offset using 8,192 silent samples in STD (16,384 in HQ) and subtracts it. Each model runs strictly at its trained sample rate; creative tape wow/flutter interpolation runs after the GRU stage and is disabled in the teacher. Unsupported host rates pass dry audio.

## 0.2.0 physical study

[EXP2 audit](../validation/exp2-alignment.json) compares local dry RNN predictions with published Supervised 1 examples marked DELAY and NOISE Real. Both files in each comparison are mono, without a second pilot channel. The dry output has 212,308 frames and the references have 213,424. Global cross-correlation peaks at 8,191 to 8,195 frames. Short-window estimates vary, including an ambiguous 8,419-frame outlier in example 84. Correlations after local lag correction range from 0.433 to 0.999. The audit records RMS and signed correlation. It does not recover an independent noise stem or establish phase equivalence.

[Maxell alignment](../validation/akai-alignment.json) uses channel 1 audio, channel 2 pilot and a 7,056-frame coarse target offset. Linear interpolation between 100 Hz pilot positions corrects the remaining fractional timing variation. The train/validation/test excerpts have median one-second correlations of 0.887/0.908/0.919 after correction. Residual waveform lags reach -19 samples. There is no per-file level normalization, added transport or injected hiss in the training targets. Physical capture noise and residual timing errors remain possible.

The historical Train and Val inputs are near duplicates despite distinct hashes. The new test uses separate excerpt ranges with a one-second envelope overlap check. Original recording-level separation remains unverified. Neither the historical pilot nor these results constitute a blind generalization benchmark.

[Study CSV](../validation/akai-study.csv) records seeds 19 and 41, scratch and fine-tuned models, a frozen CHOW baseline and a causal 32-tap least-squares FIR fit on Train. The FIR uses stride 11 and a relative singular value cutoff of 1e-4 to avoid unstable fits on oversampled audio. Validation ranks four runs by ESR + 0.02 times MR-STFT. Final scores use the first 128 windows of 2048 samples per split with matched context per rate. Absolute duration varies across rates. Level bins are input-energy thirds. Transient MAE uses the highest 5 percent of target differences.

| Internal Hz | Width | Selected | Val ESR | Val CHOW | Val FIR | Test ESR | Test CHOW | Test FIR | Max tone error (dB) |
|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
| 44100 | 16 | scratch 19 | .0249 | .0732 | .0453 | .0156 | .0467 | .1007 | 1.4 |
| 48000 | 16 | transfer 19 | .0245 | .0758 | .0441 | .0163 | .0579 | .1148 | 1.0 |
| 96000 | 16 | scratch 19 | .0212 | .0635 | .0603 | .0310 | .0613 | .2512 | 1.0 |
| 88200 | 32 | transfer 41 | .0214 | .0712 | .0615 | .0173 | .0651 | .2410 | 0.8 |
| 96000 | 32 | scratch 41 | .0207 | .2215 | .0610 | .0131 | .1040 | .2498 | 1.1 |
| 192000 | 32 | transfer 41 | .0207 | .0648 | .0615 | .0202 | .0586 | .2059 | 0.9 |

At 44.1 kHz scratch test ESR ranges from .01477 to .01561 and transfer from .01366 to .01452. The selected model has a higher MR-STFT than the FIR (2.229 vs 1.658) and a -0.85 dB gain error. A finite FIR has less memory than the recurrent models. These results alone cannot isolate saturation, hysteresis or a particular tape formulation. The [paper](https://arxiv.org/pdf/2305.16862) reports limited saturation for the tested recorder and tapes. No extra saturation was imposed. Akai here means a local approximation to the aligned signal path, without a generative noise or transport model.

## Scotch at 3.75 IPS

The full [dataset archive](https://zenodo.org/records/8085482) holds four Scotch pairs at 44.1 kHz, recorded at 3.75 IPS. The study uses the same excerpt windows, seeds and ranking as Maxell, with a 14,112-frame coarse offset. See the [alignment audit](../validation/akai-scotch-alignment.json) and [study CSV](../validation/akai-scotch-study.csv).

The first winners met the waveform limits but boosted 10 kHz by 12 to 14 dB, against 5.6 dB in the capture, and 14 kHz by about 20 dB, where the capture has no usable signal. The music has almost no energy there, so waveform error does not see it. The aligned target also led the input by 0.048 ms, which a causal model imitates by boosting treble. The [training notes](training.md#020-scotch-experiment) describe the correction. Every model must now also stay within 2 dB of the [measured response](../validation/akai-scotch-response.json) from 300 Hz to 12 kHz.

| Internal Hz | Width | Selected | Val ESR | Val CHOW | Val FIR | Test ESR | Test CHOW | Test FIR | Max tone error (dB) |
|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
| 44100 | 16 | transfer 41 | .1247 | .1378 | .1021 | .0077 | .1114 | .0760 | 1.6 |
| 48000 | 16 | scratch 41 | .1258 | .1384 | .0891 | .0084 | .1088 | .0871 | 1.3 |
| 96000 | 16 | scratch 41 | .1008 | .1383 | .0727 | .0173 | .0836 | .2057 | 1.2 |
| 88200 | 32 | transfer 19 | .0998 | .1569 | .0805 | .0082 | .1020 | .1956 | 1.6 |
| 96000 | 32 | scratch 41 | .1013 | .6145 | .0738 | .0102 | .2066 | .2041 | 1.2 |
| 192000 | 32 | scratch 41 | .1003 | 1.0605 | .0673 | .0188 | .3094 | .1629 | 1.6 |

The FIR has lower validation error than every selected model and higher test error, so these results do not show a nonlinear advantage. The capture itself is bright: about +4 dB at 3 kHz and +6 dB from 6 to 10 kHz. Nothing above 12 kHz is measured. The model follows an assumed 12 dB/octave roll-off there. Tape and speed change together, so differences from Maxell cannot be credited to speed alone.

The first Maxell packs had a milder form of the same fault, 4 to 5 dB at 10 kHz against -1 dB in the [capture](../validation/akai-maxell-response.json). They were retrained with the same steps. The [gain table](../validation/akai-treble.json) lists every shipped Akai pack.

## Modelled Akai Bias

The dataset has no bias sweep, so Akai Bias comes from the manufacturer's graph for Maxell UD50/35 at 19.05 cm/s. The [digitized readings](../validation/akai-bias-curves.json) cover -5 to +5 dB. The dataset does not name its exact Maxell product, so the match is an assumption. The same curves are applied to Scotch, which has no published match here.

- **Tone and level:** a one-pole split at 2 kHz applies the published 400 Hz and 10 kHz sensitivity changes. At 3.75 IPS the split moves to 1 kHz, because recording loss follows wavelength. That scaling is a model, not a reading.
- **Distortion:** under-bias adds third harmonic. At 400 Hz and 0.4 amplitude the left end adds the published -26.2 dB to the distortion each Maxell pack already captured, within 4 dB. The total ranges from -28.0 to -21.4 dB. The packs learned different harmonic phases, so the added harmonic can partly cancel at other tones. One case was seen at 1 kHz on the 48 kHz STD pack.
- **Level reference:** the captures have no flux reference. Output amplitude 0.4 stands for the published test level because the 48 kHz STD pack reaches the nominal -34.9 dB distortion there.
- **Direction:** left is under-bias. The CHOWTape knob was reversed in XML v6 so that left is brighter on both models. Its distortion still rises most at its dark end, now the right, while Akai distortion rises at the left.
- **Limit:** over-bias changes tone and level but does not remove distortion already captured by the model.

`Tests/test_controls.py` compares the VST3 with the readings within 1 dB at four knob positions, for Maxell at each tested rate and quality. Bias on Scotch is not compared with any reading. Listening is pending.
