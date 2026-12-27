# 03: Unified Windows & Linux CUDA release CLI (preflight, package, and gh upload)

**What to build:** A single cross-platform Python CLI lets the maintainer run the exact same command on Windows or Ubuntu to validate prerequisites, build and run GPU tests, build the clean `BUILD_TESTING=OFF` VST3, verify the bundle, package `Borato-NT1-VST3-Windows-x64-CUDA.zip` or `Borato-NT1-VST3-Linux-x64-CUDA.tar.gz` with SHA-256, and upload it to a GitHub release tag via `gh`.

**Blocked by:** 01: Cross-platform CUDA build & worker thread support (Windows and Linux), 02: Linux GPU test suite, CPU telemetry, and burst verification on RTX 4060

**Status:** done

- [x] `--check-only` validates all required tools, JUCE 9.0.7 presence, `gh` auth (when uploading), and warns on Linux GCC/NVCC version mismatch without starting a build.
- [x] Release packaging rejects leaked Standalone outputs and verifies the OS-specific VST3 binary and `moduleinfo.json` before archiving.
- [x] The generated `.zip` (Windows) and `.tar.gz` (Linux) match the official CPU release layout and pass archive integrity checks with SHA-256 output.
- [x] `--upload --tag <tag>` publishes or updates the asset on the target GitHub release via `gh release upload --clobber`.

## Comments

- Implemented in `2dc0030` and refactored to `PlatformConfig` dataclass + JUCE 9.0.7 version check + `--fresh` release configure in `d491a89`.
- CLI seam tests (`Tests/test_release_cuda.py`) pass `4/4` covering both `.tar.gz` and `.zip` archive layouts, Standalone leak rejection, missing binary rejection, and `--upload` tag validation.
- Published `Borato-NT1-VST3-Linux-x64-CUDA.tar.gz` (`16,665,047` bytes, `sha256:ed0ab6082dbc83033a4316dc128bd9e6a902f68a9bf08c712cec6520a4d0055c`) to `v0.2.0` via `gh release upload --clobber` after local DAW verification.
