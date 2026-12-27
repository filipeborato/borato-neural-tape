# 02: Linux GPU test suite, CPU telemetry, and burst verification on RTX 4060

**What to build:** Running the CUDA test preset on Ubuntu Linux with an NVIDIA RTX 4060 executes the full CTest suite headlessly (`ShippedModels`, `CudaCheck`, and `NT1Standalone` via `xvfb-run`), reports real Linux process CPU utilization in offload telemetry, and writes burst-mode CSV reports cleanly even from a fresh checkout.

**Blocked by:** 01: Cross-platform CUDA build & worker thread support (Windows and Linux)

**Status:** done

- [x] `ShippedModels`, `CudaCheck`, and `NT1Standalone` pass end-to-end on Ubuntu Linux with an RTX 4060 (`max_error < 5e-5` and 8-instance GPU offload gate met).
- [x] Offload and soak telemetry report non-zero, accurate process CPU percentage on Linux.
- [x] Running with `NT1_BURST=1` from a clean checkout creates its output directory automatically and completes without error.

## Comments

- Verified on Ubuntu Linux with NVIDIA GeForce RTX 4060 (driver `580.196.07`, `nvcc 12.4.131`):
  - `CudaCheck`: mean `99.70 us`, p95 `109.66 us`, p99 `127.39 us`, max error STD `1.43e-6` / HQ `3.34e-6`.
  - 8-instance offload @ 48 kHz / 256 frames (`0` late batches): STD CPU `1313.7 us` (`32.4%`) -> GPU `181.8 us` (`14.0%`, -86%); HQ CPU `7225.7 us` (`145.8%`, 375 missed) -> GPU `339.8 us` (`16.6%`, -95%, 0 missed).
  - `NT1_BURST=1` from clean directory: created `build/v02/gpu/burst.csv` automatically, max error `1.19e-7`, `switches=1`.
