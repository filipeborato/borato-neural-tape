# Real-Time Safety Review

## 1. Overall Verdict

Acceptable for controlled evaluation on CPU. GPU execution remains experimental. Evidence comes from short runs on Windows 11 Pro, Ryzen 7 5700X, and RTX 4060. Not certified for live production use.

## 2. Critical Issues

The original fixed delay in the CUDA prototype was insufficient for 1,024-sample blocks. The fix sizes the queue in `prepare`, reserves a 3-job margin, and computes late batches on the CPU from the delayed input. No driver waits occur inside `processBlock`. The worker thread waits on a CUDA event without a timeout, so a stalled driver delays destruction but not audio. There is no hard real-time bound on synchronous copies, resource teardown, or worker destruction if the driver stalls; preparation and destruction belong to the non-audio lifecycle.

## 3. Important Issues

Warm-up silence was increased from 1,024 to 8,192 samples (16,384 in HQ) after observing residual DC offset at 96 kHz. With extreme inputs, neural excitation is clamped to ±2. Wet/dry mixing and output gain can exceed 0 dBFS; there is no output limiter, so monitor with headroom. STD mode (`1×`) shows folded third-harmonic aliasing on high-frequency tones; HQ mode (`2×` polyphase IIR oversampling + `GRU32`) reduces audible-band folded H3 by ~79–81 dB at the expense of higher CPU load (especially at 96 kHz host rate with small buffers).

## 4. Hypotheses to Validate

Benchmarks do not cover prolonged scheduler stalls, DPC spikes, full mixing session loads, audio driver interrupts, all DAWs, or blind listening. Lock-free and allocation-free behavior in `processBlock` was verified by code inspection; no heap tracker, ASan, or TSan was run. Acoustic stability outside trained amplitude bounds requires listening. Host automation updates targets per callback, so partition-invariance checks use fixed parameters.

## 5. Applied Safeguards

Control values are read via atomic pointers with 20 ms smoothing ramps. Bias correction uses 12 causal features per channel in fixed memory, and history keeps tracking at the center position. CUDA latency covers dry signal, aligned dry (HQ), model input, and per-sample parameters. Device switching runs on the worker thread. GPU parity is checked in tests. During playback the worker rejects non-finite states. No model loading, string allocation, file I/O, logging, device creation, mutexes, or explicit waits occur in the audio loop. GUI assets and decompression live exclusively in the editor. `reset` restores resting GRU state, transport phase, delay lines, and noise seeds. Zero hiss adds no energy.

## 6. Tests

[CPU-only benchmarks](../validation/cpu-only.csv) cover mono and stereo, 1 and 2 serial instances, three sample rates, and five buffer sizes (10 warm-up + 100 measured blocks per condition), with 0 deadline misses across 6,000 callbacks (worst block 59.70% of deadline; 48 kHz, 256 samples, stereo, 1 instance: 459 µs mean, 630 µs p99 for a 5,333 µs deadline).

Test executables verify variable partitioning, non-finite input handling, silent channels, inter-buffer state continuity, reset, impulses, control bounds, XML state migration, preset switching, HQ oversampling, and GUI captures. The CUDA suite verifies GPU-vs-CPU parity, invalid device fallback, and PDC stability. It also forces late batches, device loss, backend changes and model changes during playback, and compares each with an offline CPU render. Prolonged tests under real DAW sessions are recommended before fixing track budgets.

## 7. Reviewed Code

[PluginProcessor.cpp](../Source/PluginProcessor.cpp), [AudioEngine.cpp](../Source/DSP/AudioEngine.cpp), [Gru.h](../Source/Neural/Gru.h), [GpuPipeline.cpp](../Source/Neural/GpuPipeline.cpp), and [CudaDevice.cu](../Source/Neural/CudaDevice.cu). Offline rendering uses host `isNonRealtime()`. CPU outputs remain valid even if the host does not flag offline mode, though only explicit offline mode excludes minor CUDA rounding differences.

## 0.2.0 switching measurements

The always-running three-profile prototype averaged 716 microseconds in the 48 kHz stereo 256-frame CHOW case. With a bounded warm-up the same test averaged 458 microseconds. The measurements were separate short runs under desktop load. The chosen transition uses 256 new input frames before the ramp (5.33 ms at 48 kHz). At an unsupported host rate the engine returns the input untouched. There is no PDC change or burst of history replay. Rapid reversals reuse histories. No new callback allocations, locks, driver calls or destruction were identified in code review.

[Serial CPU stress](../validation/family-cpu.csv) uses 100 measured blocks after ten warm-ups. At one instance the p50/p99/max times in microseconds were 453/482/501 for CHOW, 456/526/549 for Akai and 882/991/1372 when switching every five blocks. Akai now costs the same as CHOW, because it also runs both speeds so IPS changes can crossfade. With a 5333 microsecond deadline, synchronized switching missed 0, 1, 96, 100 and 100 blocks at 1, 4, 8, 16 and 32 instances. Without switching, eight instances missed 0 blocks on CHOW and 1 on Akai. Object bytes exclude heap allocations and shared resources. This is a serial stress test, not a DAW track limit.
