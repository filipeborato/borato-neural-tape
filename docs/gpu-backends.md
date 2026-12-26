# Experimental CUDA Backend

## Choice

The [GPU Audio SDK page](https://gpu.audio/sdk) and [pinned repository](https://github.com/gpuaudio/gpuaudio-sdk/tree/4cde62009594e0f4f1db712d27be4fea8b0d06c8) cover NAM with LSTM/WaveNet, RT3S source separation, and processing examples. Its [setup](https://github.com/gpuaudio/gpuaudio-sdk/blob/4cde62009594e0f4f1db712d27be4fea8b0d06c8/installation/main.md) separates CUDA 12.9 for NVIDIA and HIP 6.4.2 for AMD on Windows plus macOS flows, and its NC-SA license precludes general commercial redistribution. No GPU Audio SDK component was linked into NT-1.

The [TensorRT guide](https://docs.nvidia.com/deeplearning/tensorrt/archives/tensorrt-803/pdf/TensorRT-Developer-Guide.pdf) describes replacing legacy RNN APIs with explicit loops, which would require custom state handling and conversion benchmarking. Instead, NT-1 uses a dedicated CUDA kernel (`CudaDevice.cu`): 16 lanes per profile/channel (`infer`) for STD (`GRU16`, 128 frames) and a full 32-lane warp per profile/channel (`inferHq`) for HQ (`GRU32`, 256 2×-oversampled frames).

## Lifecycle

The default CPU build has no driver dependency. The CUDA build supports Windows (MSVC) and Linux (GCC/Ninja) with CUDA Toolkit 12.4+, static runtime (`CUDA::cudart_static`), and a configurable SM target (`NT1_CUDA_ARCH`, default `sm_89`). During playback, the worker enumerates devices, opens the selected device, allocates model/job buffers, and runs warm-up kernels for both STD and HQ. Only successful kernel execution and valid batch consumption illuminate the `GPU` button. Only an RTX 4060 has been tested (Windows and Ubuntu Linux).

In the CUDA build at any supported sample rate, PDC is `128 × (3 + ceil(clamp(maximumBlock, 1, 1024) / 128))`: 512 samples for max block 64/128, and 640, 896, and 1,408 for 256, 512, and 1,024. Pure CPU builds report zero PDC. Transitions keep PDC constant until the next `prepareToPlay`. If initialization fails, CPU fallback keeps the reserved latency. A background worker polls `requestGpu` while idle and initializes the device only when requested. The LED display shows `...` while warming up and `CPU` if initialization fails. Offline rendering (`isNonRealtime()`) uses aligned CPU results even if CUDA is active.

Audio accumulates 128 host frames per job (256 oversampled frames in HQ). Sixteen lock-free slots carry atomic ownership and sequence numbers. The delay line holds the model input, not a finished prediction, so the audio thread runs a model only when a frame leaves the line without a CUDA result.

A chain is a run of consecutive batches. Its first batch carries the CPU recurrent state. Each later batch starts from the state the previous one returned, so both speed histories stay continuous without CPU inference. When a batch is late, the CPU takes the last returned state and computes that batch in its normal time. No catch-up or crossfade is needed, because the input is still in the delay line. If the GPU falls more than one batch behind, or the family, quality, device or backend changes, the chain ends and a new one starts from the current CPU state. The CPU also covers priming, crossfades and offline rendering.

One worker thread serves every instance in the process and runs up to 64 batches per launch. The state and the audio make a round trip through host memory with each batch. The worker waits on a blocking CUDA event and a high-resolution timer, so it does not occupy a core. An idle GPU can need up to a second to raise its clocks. The CPU plays that time, with the late batches counted in the tooltip. Hosts that render tracks ahead, such as REAPER, sometimes ask for more audio at once than the delay line holds. The CPU fills those batches too. The GPU button stays lit unless a full second passes without a CUDA batch. Opening a device for a new instance briefly moves the other instances to the CPU.

Bias, oversampling, transport and noise stay on the CPU.

## Measurements

- [CudaCheck](../validation/cuda.csv) on RTX 4060 (500 stereo jobs of 128 frames at 48 kHz, state kept on the GPU): mean `139.2 µs`, p95 `155.4 µs`, p99 `200.1 µs`, max `262.7 µs`; max discrepancy vs C++ CPU reference `1.39 × 10⁻⁶` (STD) and `3.04 × 10⁻⁶` (HQ).
- [Pipeline test](../validation/pipeline.csv): verified CPU-vs-GPU parity across 44.1, 48, and 96 kHz, 1 and 2 channels, buffer sizes 64–1,024, invalid-device fallback and recovery, all 10 factory presets in STD, and HQ mode across 44.1/48/96 kHz (`max_error <= 3.55 × 10⁻⁶`).
- [nvidia-smi telemetry](../validation/device.csv) during an earlier run showed 0–45% GPU utilization and 2,265–2,625 MiB total board memory (including desktop and other apps). Multi-GPU setups and hot device removal have not been benchmarked.

### CPU against GPU

Eight stereo instances at 48 kHz and 256 frames need 92% less audio-thread time in STD and 97% less in HQ. In a 600-second run with four Akai STD and four CHOWTape HQ instances, 106 of 1,799,782 batches were late after the first second, and the largest difference from the offline CPU render was 3.8e-07. [Raw timings](../validation/gpu-soak.csv) and [long run](../validation/gpu-parity.csv), on an RTX 4060 and Ryzen 7 5700X. Times are for all instances together, processed in series, with a 5,333 us deadline.

| Quality | Instances | Backend | p50 (us) | p99 (us) | Max (us) | Missed deadlines | Late batches | Process CPU (% of one core) |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| STD | 1 | CPU | 430 | 664 | 1011 | 0 | - | 17 |
| STD | 1 | GPU | 40 | 70 | 144 | 0 | 0 | 13 |
| STD | 4 | CPU | 1727 | 2512 | 3288 | 0 | - | 43 |
| STD | 4 | GPU | 150 | 222 | 284 | 0 | 0 | 15 |
| STD | 8 | CPU | 3418 | 4827 | 6347 | 2 | - | 73 |
| STD | 8 | GPU | 292 | 333 | 396 | 0 | 0 | 18 |
| STD | 16 | CPU | 6814 | 7983 | 9268 | 937 | - | 140 |
| STD | 16 | GPU | 592 | 800 | 987 | 0 | 0 | 28 |
| STD | 32 | CPU | 13738 | 15390 | 19683 | 937 | - | 284 |
| STD | 32 | GPU | 1196 | 1673 | 2342 | 0 | 0 | 40 |
| HQ | 1 | CPU | 2230 | 3474 | 4117 | 0 | - | 50 |
| HQ | 1 | GPU | 60 | 114 | 208 | 0 | 0 | 12 |
| HQ | 4 | CPU | 8880 | 10894 | 15677 | 937 | - | 181 |
| HQ | 4 | GPU | 226 | 358 | 510 | 0 | 0 | 17 |
| HQ | 8 | CPU | 17794 | 23852 | 27285 | 937 | - | 370 |
| HQ | 8 | GPU | 450 | 637 | 766 | 0 | 0 | 20 |
| HQ | 16 | CPU | 35588 | 39536 | 50426 | 937 | - | 722 |
| HQ | 16 | GPU | 902 | 1201 | 1460 | 0 | 0 | 30 |
| HQ | 32 | CPU | 70922 | 76950 | 84276 | 937 | - | 1438 |
| HQ | 32 | GPU | 1804 | 2459 | 2896 | 0 | 0 | 57 |

Reproduce with `NT1_SOAK=600` set while running the `NT1Standalone` test of the CUDA build.

## 0.2.0 scope

The CUDA device holds a slow and a fast pack for each family, both qualities and up to three host rates. A job names its rate, quality and family. GPU audio resumes after a model change once one family is fully active. [GPU Offload Spec](gpu-offload-spec.md) records the goal and the gate.
