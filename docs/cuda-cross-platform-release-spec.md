# Cross-Platform CUDA Build, Test, and Release Spec (Windows & Linux)

**Status:** implemented (Linux RTX 4060 verified and published to `v0.2.0`; Windows path preserved and covered by CLI tests)

## Problem Statement

GitHub Actions runners do not have NVIDIA GPUs, so the CI release workflow only builds and publishes the CPU variants (Windows, Linux, macOS). To ship CUDA-accelerated VST3 builds on every release, the maintainer has to boot into Windows to build, test, and upload the Windows CUDA asset, and boot into Ubuntu Linux to build, test, and upload the Linux CUDA asset.

Today, the CUDA backend cannot even compile on Linux because the build configuration rejects non-MSVC toolchains, hardcodes Windows-only `nvcc` flags and a minimum CUDA 13.4 toolkit (incompatible with the Ubuntu RTX 4060 driver's CUDA 13.0 ceiling and apt's CUDA 12.4 package), and the GPU worker thread depends directly on Win32 timer and priority APIs. On top of that, packaging and uploading CUDA assets via `gh` is completely manual and OS-fragmented.

## Solution

Make the CUDA backend, CMake presets, GPU test suite, and release packaging genuinely cross-platform across **Windows (MSVC)** and **Linux (GCC/Ninja)** with a single shared workflow:

- Abstract the worker thread's sub-millisecond sleep, idle sleep, and thread-priority hint behind a minimal OS boundary so Windows preserves its exact high-resolution waitable timer behavior while Linux uses standard microsecond sleeps and best-effort real-time scheduling.
- Generalize CUDA compilation in CMake to support both Windows and Linux with configurable SM architecture (default `sm_89`), optional `nvcc` host compiler override (needed when Linux system GCC is newer than `nvcc` supports), and static CUDA runtime linking.
- Report real process CPU time on Linux inside the GPU offload benchmark test, and ensure burst-mode output directories exist on clean checkouts.
- Provide OS-conditioned CMake presets and a single zero-dependency Python release CLI that runs the exact same preflight → test build → GPU CTest → clean release build → bundle verification → archive + SHA-256 → `gh release upload` flow on whichever OS the maintainer boots into.

## User Stories

1. As a maintainer releasing a new version on Ubuntu Linux, I want to run a single preflight command before compiling, so that I immediately know whether `nvcc`, `ninja`, `xvfb-run`, `gh`, or the pinned JUCE 9.0.7 checkout is missing.
2. As a maintainer on Ubuntu with a newer system GCC (e.g., GCC 15) and an older CUDA toolkit (e.g., CUDA 12.4), I want to pass an optional host C++ compiler to `nvcc`, so that CUDA compilation succeeds without downgrading my system compiler.
3. As a maintainer on Ubuntu with an NVIDIA driver supporting CUDA 13.0, I want the build system to accept CUDA Toolkit 12.4 and newer, so that I can build on Linux without requiring the Windows-only CUDA 13.4 toolkit.
4. As a maintainer building CUDA on Linux, I want the GPU worker thread to compile and run without Win32 headers, while keeping microsecond polling cadence and best-effort thread priority, so that real-time audio deadlines are met on Linux just as on Windows.
5. As a maintainer building CUDA on Windows, I want my existing Windows MSVC high-resolution waitable timer, thread priority, and CMake presets to remain unchanged in behavior, so that nothing regresses on the already-verified Windows path.
6. As a maintainer targeting a different NVIDIA GPU generation in the future, I want the CUDA SM architecture to be configurable at configure time with `sm_89` as default, so that I do not have to edit build files.
7. As a maintainer verifying a Linux CUDA build on an RTX 4060, I want the full CTest suite (`ShippedModels`, `CudaCheck`, and headless `NT1Standalone` via `xvfb-run`) to execute end-to-end, so that numerical parity, fallback behavior, and the 8-instance GPU offload gate are proven on Linux hardware.
8. As a maintainer inspecting Linux GPU offload telemetry, I want process CPU percentage to be measured accurately on Linux, so that CPU-vs-GPU comparisons are meaningful and not reported as zero.
9. As a maintainer running burst-mode GPU stress tests from a clean checkout, I want the output directory to be created automatically, so that the burst CSV report never fails silently.
10. As a maintainer packaging a CUDA release on either Windows or Linux, I want a clean `BUILD_TESTING=OFF` build to be verified for missing VST3 binaries/metadata and leaked Standalone binaries before archiving, so that broken or instrumented builds are never published.
11. As a maintainer publishing CUDA assets to GitHub Releases, I want the same CLI to produce `Borato-NT1-VST3-Windows-x64-CUDA.zip` on Windows and `Borato-NT1-VST3-Linux-x64-CUDA.tar.gz` on Linux matching the official CPU release archive layout, print its SHA-256, and upload it via `gh` with `--clobber`.

## Implementation Decisions

- **Single cross-platform release orchestrator:** Use a pure Python 3 standard-library CLI instead of separate PowerShell and Bash scripts, so Windows and Linux share identical validation, staging, checksum, and `gh` upload logic with zero third-party package dependencies.
- **OS-conditioned CMake presets:** Keep the existing Windows presets intact and add Windows and Linux CUDA configure/build/test presets guarded by `hostSystemName` conditions, with separate binary directories for test (`BUILD_TESTING=ON`) and distribution (`BUILD_TESTING=OFF`) builds.
- **CUDA toolkit & compiler portability:** Lower the CMake CUDA Toolkit floor to 12.4 (covering Ubuntu apt 12.4, NVIDIA Linux 13.0, and Windows 13.4), use `-Xcompiler=/MD` + `.lib` on MSVC and `-Xcompiler=-fPIC` + `.a` on Linux, keep `CUDA::cudart_static` on both, and expose cache variables for SM architecture (`sm_89`) and optional `nvcc` host compiler (`-ccbin`).
- **Worker thread platform seam:** Keep the Win32 `ShortSleep` (high-resolution waitable timer) and `THREAD_PRIORITY_HIGHEST` intact under `_WIN32`, and provide a Linux/POSIX implementation using `std::this_thread::sleep_for` (200 µs active / 5 ms idle) and best-effort `pthread_setschedparam` (`SCHED_RR`, non-fatal when unprivileged).
- **Linux process CPU measurement:** Implement Linux process CPU timing using `clock_gettime(CLOCK_PROCESS_CPUTIME_ID)` alongside the existing Win32 `GetProcessTimes` implementation.
- **Archive parity with CI:** Mirror the exact root layout of the CPU release workflow (the `Borato NT-1.vst3` bundle plus `LICENSE`, `THIRD_PARTY_NOTICES`, `README.md`, and `docs/presets.md`) in `.zip` on Windows and `.tar.gz` on Linux.

## Testing Decisions

Testing operates at three high-level seams that already exist in the project, adding no internal unit-test coupling:

1. **Preflight & preset discovery seam:** Invoke CMake preset listing and the release CLI in `--check-only` mode on the host OS to verify preset validity, tool discovery, JUCE presence, and compiler-compatibility warnings without modifying build outputs.
2. **GPU hardware verification seam (CTest):** Execute the existing `ShippedModels`, `CudaCheck`, and `NT1Standalone` tests (wrapped with `xvfb-run -a` on Linux) against real RTX 4060 hardware to prove numerical parity (`< 5e-5`), device fallback/recovery, 10-preset parity, Akai 4000D parity, accurate Linux CPU telemetry, and the 8-instance offload speed gate.
3. **Distribution artifact seam:** Inspect the staged `BUILD_TESTING=OFF` output and generated archive to assert absence of Standalone binaries, presence of the OS-specific VST3 binary and `moduleinfo.json`, and valid archive integrity before any `gh release upload`.

Prior art: the existing Linux and Windows CPU release build/test/package pipeline and the GPU offload validation suite.

## Out of Scope

- Running CUDA tests on GitHub-hosted CI runners (no NVIDIA GPUs available).
- Multi-architecture fatbins or PTX fallback beyond the configurable single `-arch` target (`sm_89` default).
- Separate VST3 plugin IDs for CPU vs CUDA builds (they intentionally remain `Bora`/`BNt1`).
- macOS GPU / Metal backend.

## Further Notes

- On Ubuntu 26.04 (Resolute) with NVIDIA driver `580.196.07` (CUDA 13.0) and system `g++ 15.2`, installing Ubuntu's `nvidia-cuda-toolkit` (`12.4`) also requires `g++-13` passed via `--host-compiler g++-13`, unless NVIDIA's official CUDA 13.0 toolkit is installed instead.
- Running `CudaCheck` and `NT1Standalone` writes screenshots and CSVs into `validation/`; verify `git status` after local release runs so generated test artifacts are not committed accidentally.
