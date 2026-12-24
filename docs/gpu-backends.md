# Experimental CUDA Backend

## Choice

The [GPU Audio SDK page](https://gpu.audio/sdk) and [pinned repository](https://github.com/gpuaudio/gpuaudio-sdk/tree/4cde62009594e0f4f1db712d27be4fea8b0d06c8) cover NAM with LSTM/WaveNet, RT3S source separation, and processing examples. Its [setup](https://github.com/gpuaudio/gpuaudio-sdk/blob/4cde62009594e0f4f1db712d27be4fea8b0d06c8/installation/main.md) separates CUDA 12.9 for NVIDIA and HIP 6.4.2 for AMD on Windows plus macOS flows, and its NC-SA license precludes general commercial redistribution. No GPU Audio SDK component was linked into NT-1.

The [TensorRT guide](https://docs.nvidia.com/deeplearning/tensorrt/archives/tensorrt-803/pdf/TensorRT-Developer-Guide.pdf) describes replacing legacy RNN APIs with explicit loops, which would require custom state handling and conversion benchmarking. Instead, NT-1 uses a dedicated CUDA kernel (`CudaDevice.cu`): 16 lanes per profile/channel (`infer`) for STD (`GRU16`, 128 frames) and a full 32-lane warp per profile/channel (`inferHq`) for HQ (`GRU32`, 256 2×-oversampled frames).

## Lifecycle

The default CPU build has no driver dependency. The CUDA build uses NVCC 13.4, static runtime, and target `sm_89`. During playback, the worker enumerates devices, opens the selected device, allocates model/job buffers, and runs warm-up kernels for both STD and HQ. Only successful kernel execution and valid batch consumption illuminate the `GPU` button. Only an RTX 4060 has been tested.

In the CUDA build at any supported sample rate, PDC is `128 × (3 + ceil(clamp(maximumBlock, 1, 1024) / 128))`: 512 samples for max block 64/128, and 640, 896, and 1,408 for 256, 512, and 1,024. Pure CPU builds report zero PDC. Transitions keep PDC constant until the next `prepareToPlay`. If initialization fails, CPU fallback keeps the reserved latency. A background worker polls `requestGpu` every 5 ms while idle and initializes the device only when requested. The LED display shows `...` while warming up and `CPU` if initialization fails. Offline rendering (`isNonRealtime()`) uses aligned CPU results even if CUDA is active.

Audio accumulates 128 host frames per job (256 oversampled frames in HQ). Sixteen lock-free slots carry atomic ownership and monotonic sequence IDs. The worker never touches the DAW audio buffer directly. Each job begins from the continuous CPU recurrent state, while both speed histories remain tracked. The delay ring holds dry audio, phase-aligned HQ dry audio, parameters, Bias correction, and CPU safety predictions over the same latency. Late batches or batches exceeding `5 × 10⁻⁵` error fall back to the CPU safety output, tracked via separate `underruns` and `mismatches` counters. `reset()` advances the sequence offset to discard stale in-flight jobs.

Because CPU inference still executes continuously for safety verification and state continuity, this prototype **does not reduce CPU load**.

## Measurements

- [CudaCheck](../validation/cuda.csv) on RTX 4060 (500 stereo jobs of 128 frames at 48 kHz): mean `131.2 µs`, p95 `295.6 µs`, p99 `541.4 µs`, max `896.7 µs`; max discrepancy vs C++ CPU reference `1.37 × 10⁻⁶` (STD) and `3.16 × 10⁻⁶` (HQ).
- [Pipeline test](../validation/pipeline.csv): verified CPU-vs-GPU parity across 44.1, 48, and 96 kHz, 1 and 2 channels, buffer sizes 64–1,024, invalid-device fallback and recovery, all 10 factory presets in STD, and HQ mode across 44.1/48/96 kHz (`max_error <= 2.21 × 10⁻⁶`).
- [nvidia-smi telemetry](../validation/device.csv) during an earlier run showed 0–45% GPU utilization and 2,265–2,625 MiB total board memory (including desktop and other apps). Multi-GPU setups, hot device removal, and heavy concurrent CUDA instances have not been benchmarked.

## 0.2.0 scope

The CUDA device holds a slow and a fast pack for each family. A job names its family, and the kernels read the matching weights and recurrent states. During priming and crossfades the callback uses CPU predictions with the existing delay, and GPU audio resumes once one family is fully active. Changes to family, GPU eligibility, device or quality advance a generation counter and invalidate the active batch. Consumption checks generation, device, sequence, quality, family and numerical parity. Bias is added on the CPU for both families.

The CPU still runs all active models, so GPU mode has no performance benefit today. [GPU Offload Spec](gpu-offload-spec.md) proposes how to change that.
