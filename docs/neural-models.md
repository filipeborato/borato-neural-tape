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
