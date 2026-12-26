# 03: Unified Windows & Linux CUDA release CLI (preflight, package, and gh upload)

**What to build:** A single cross-platform Python CLI lets the maintainer run the exact same command on Windows or Ubuntu to validate prerequisites, build and run GPU tests, build the clean `BUILD_TESTING=OFF` VST3, verify the bundle, package `Borato-NT1-VST3-Windows-x64-CUDA.zip` or `Borato-NT1-VST3-Linux-x64-CUDA.tar.gz` with SHA-256, and upload it to a GitHub release tag via `gh`.

**Blocked by:** 01: Cross-platform CUDA build & worker thread support (Windows and Linux), 02: Linux GPU test suite, CPU telemetry, and burst verification on RTX 4060

**Status:** ready-for-agent

- [ ] `--check-only` validates all required tools, JUCE 9.0.7 presence, `gh` auth (when uploading), and warns on Linux GCC/NVCC version mismatch without starting a build.
- [ ] Release packaging rejects leaked Standalone outputs and verifies the OS-specific VST3 binary and `moduleinfo.json` before archiving.
- [ ] The generated `.zip` (Windows) and `.tar.gz` (Linux) match the official CPU release layout and pass archive integrity checks with SHA-256 output.
- [ ] `--upload --tag <tag>` publishes or updates the asset on the target GitHub release via `gh release upload --clobber`.
