# GPU Offload Spec

Status: proposal, not scheduled. Applies to CHOWTape and Akai 4000D.

## Problem

The GPU button suggests that CUDA takes work away from the CPU. It does not. The plugin plays CUDA output when a batch arrives on time, but the CPU still runs every model continuously. In the 48 kHz stereo 256-frame serial test, median block time was about 450 us for CHOWTape with or without CUDA. GPU mode also adds 512 to 1,408 samples of latency. Today it proves numerical parity and has no performance benefit.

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
| Release | After 0.2.0 |
