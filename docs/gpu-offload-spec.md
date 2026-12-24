# GPU Offload Spec

Status: implemented in 0.2.0. The speed and parity gates passed. The gate of no late batches was not met, see Result. Applies to CHOWTape and Akai 4000D.

## Result

Eight stereo instances at 48 kHz and 256 frames need 92% less audio-thread time in STD and 97% less in HQ. In a 600-second run with four Akai STD and four CHOWTape HQ instances, 106 of 1,799,782 batches were late after the first second, and the largest difference from the offline CPU render was 3.8e-07. The gate asked for no late batches. The rate is accepted because the CPU fills each one with the same samples. See [measurements](gpu-backends.md#cpu-against-gpu).

The build differs from the proposal in one point. Inference runs after the delay line instead of before it, so a late batch costs the CPU one normal block. The state also passes through host memory with each batch. A failed kernel launch is handled but was not tested, because no fault could be injected. Running after the delay line removes the catch-up, the crossfade and the main risk below. The remaining sections keep the original proposal.

## Problem

The GPU button suggested that CUDA takes work away from the CPU. It did not. The plugin plays CUDA output when a batch arrives on time, but the CPU still runs every model continuously. In the 48 kHz stereo 256-frame serial test, median block time was about 450 us for CHOWTape with or without CUDA. GPU mode also adds 512 to 1,408 samples of latency. Today it proves numerical parity and has no performance benefit.

Goal: with GPU active, the CPU stops running the neural models. If that cannot be shown by measurement, remove the button instead of keeping it as decoration.

## Why the CPU still runs

1. **State.** Every CUDA batch starts from a recurrent state copied from the CPU model.
2. **Safety.** A late batch is replaced by the CPU prediction already stored in the delay line.
3. **Check.** Each GPU sample is compared with the CPU sample (5e-5 limit).

## Proposal

1. Keep the recurrent state on the GPU between batches. Send only audio, and return the audio and the final state.
2. Stop CPU inference once the GPU is primed.
3. Keep recent input in the delay line. When a batch is late, rebuild CPU state from the last returned GPU state and that input, then crossfade to CPU.
4. Move the parity comparison to tests and an optional diagnostic mode.
5. Run all instances in one shared worker and batch them into one kernel launch. A single small GRU underuses the GPU, so any gain is expected with many instances.

## Main risk

The catch-up in step 3 happens at the worst moment, inside the audio deadline. For each latency setting, measure how many samples the CPU can replay in one block. If replay does not fit, spread it over several blocks and play the time-aligned dry signal meanwhile, or restart from the resting state and crossfade. Choose after the prototype, by measured clicks and missed deadlines.

## Prototype gate

Build the persistent-state kernel and shared worker first, without the plugin UI. Continue only if all of these hold on the reference RTX 4060:

- With 8 or more stereo instances at 48 kHz and 256 frames, audio-thread CPU time falls by at least 50 percent.
- No late batches in a ten-minute run at the current latency.
- Output matches the CPU within 5e-5 after ten minutes, so state drift stays bounded.

## Acceptance

- Forced late batches, device loss and backend changes cause no clicks above the current switching limit, no stalls and no latency change.
- p50, p99, maximum and missed deadlines are reported for 1, 4, 8, 16 and 32 instances, CPU against GPU.
- `processBlock` remains free of locks, allocations and driver calls.
- Both families, both qualities and all three host rates pass.
- Offline rendering stays on CPU and remains deterministic.

## Decisions needed

| Decision | Recommendation |
|---|---|
| Minimum useful gain | 50 percent less audio-thread time at 8 instances |
| If the gate fails | Remove the GPU button and the CUDA variant |
| Hardware | NVIDIA only. Other vendors need a separate backend. |
| Release | 0.2.0 |
