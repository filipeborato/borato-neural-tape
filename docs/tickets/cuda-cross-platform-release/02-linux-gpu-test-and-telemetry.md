# 02: Linux GPU test suite, CPU telemetry, and burst verification on RTX 4060

**What to build:** Running the CUDA test preset on Ubuntu Linux with an NVIDIA RTX 4060 executes the full CTest suite headlessly (`ShippedModels`, `CudaCheck`, and `NT1Standalone` via `xvfb-run`), reports real Linux process CPU utilization in offload telemetry, and writes burst-mode CSV reports cleanly even from a fresh checkout.

**Blocked by:** 01: Cross-platform CUDA build & worker thread support (Windows and Linux)

**Status:** ready-for-agent

- [ ] `ShippedModels`, `CudaCheck`, and `NT1Standalone` pass end-to-end on Ubuntu Linux with an RTX 4060 (`max_error < 5e-5` and 8-instance GPU offload gate met).
- [ ] Offload and soak telemetry report non-zero, accurate process CPU percentage on Linux.
- [ ] Running with `NT1_BURST=1` from a clean checkout creates its output directory automatically and completes without error.
