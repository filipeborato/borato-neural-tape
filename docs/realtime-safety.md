# Real-Time Safety Review

## 1. Overall Verdict

Acceptable for controlled evaluation on CPU. GPU execution remains experimental. Evidence comes from short runs on Windows 11 Pro, Ryzen 7 5700X, and RTX 4060. Not certified for live production use.

## 2. Critical Issues

The original fixed delay in the CUDA prototype was insufficient for 1,024-sample blocks. The fix sizes the queue in `prepare`, reserves a 3-job margin, and falls back to aligned CPU predictions for late batches. No driver waits occur inside `processBlock`. Kernel queries have a 500 ms worker timeout. There is no hard real-time bound on synchronous copies, resource teardown, or worker destruction if the driver stalls; preparation and destruction belong to the non-audio lifecycle.

## 3. Important Issues

Warm-up silence was increased from 1,024 to 8,192 samples (16,384 in HQ) after observing residual DC offset at 96 kHz. With extreme inputs, neural excitation is clamped to ±2. Wet/dry mixing and output gain can exceed 0 dBFS; there is no output limiter, so monitor with headroom. STD mode (`1×`) shows folded third-harmonic aliasing on high-frequency tones; HQ mode (`2×` polyphase IIR oversampling + `GRU32`) reduces audible-band folded H3 by ~79–81 dB at the expense of higher CPU load (especially at 96 kHz host rate with small buffers).

## 4. Hypotheses to Validate

Benchmarks do not cover prolonged scheduler stalls, DPC spikes, full mixing session loads, audio driver interrupts, all DAWs, or blind listening. Lock-free and allocation-free behavior in `processBlock` was verified by code inspection; no heap tracker, ASan, or TSan was run. Acoustic stability outside trained amplitude bounds requires listening. Host automation updates targets per callback, so partition-invariance checks use fixed parameters.

## 5. Applied Safeguards

Control values are read via atomic pointers with 20 ms smoothing ramps. Bias correction uses 12 causal features per channel in fixed memory, and history keeps tracking at the center position. CUDA latency covers dry signal, aligned dry (HQ), safety prediction, Bias correction, and per-sample parameters. Device switching runs on the worker thread. Error checks validate both channels before committing GPU output. No model loading, string allocation, file I/O, logging, device creation, mutexes, or explicit waits occur in the audio loop. GUI assets and decompression live exclusively in the editor. `reset` restores resting GRU state, transport phase, delay lines, and noise seeds. Zero hiss adds no energy.

## 6. Tests

[CPU-only benchmarks](../validation/cpu-only.csv) cover mono and stereo, 1 and 2 serial instances, three sample rates, and five buffer sizes (10 warm-up + 100 measured blocks per condition), with 0 deadline misses across 6,000 callbacks (worst block 43.85% of deadline; 48 kHz, 256 samples, stereo, 1 instance: 411 µs mean, 448 µs p99 for a 5,333 µs deadline).

Test executables verify variable partitioning, non-finite input handling, silent channels, inter-buffer state continuity, reset, impulses, control bounds, XML state migration, preset switching, HQ oversampling, and GUI captures. The CUDA suite verifies GPU-vs-CPU parity, invalid device fallback, and PDC stability. Prolonged tests under real DAW sessions are recommended before fixing track budgets.

## 7. Reviewed Code

[PluginProcessor.cpp](../Source/PluginProcessor.cpp), [AudioEngine.cpp](../Source/DSP/AudioEngine.cpp), [Gru.h](../Source/Neural/Gru.h), [GpuPipeline.cpp](../Source/Neural/GpuPipeline.cpp), and [CudaDevice.cu](../Source/Neural/CudaDevice.cu). Offline rendering uses host `isNonRealtime()`. CPU outputs remain valid even if the host does not flag offline mode, though only explicit offline mode excludes minor CUDA rounding differences.
