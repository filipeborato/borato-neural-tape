# 01: Cross-platform CUDA build & worker thread support (Windows and Linux)

**What to build:** The CUDA backend compiles and links cleanly into both the test binaries and the VST3 plugin on Linux (GCC/Ninja) as well as Windows (MSVC), using a selectable CUDA architecture (default `sm_89`), an optional host compiler override for `nvcc`, static CUDA runtime linking, and a POSIX worker-thread sleep/priority implementation alongside the existing Win32 implementation.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Linux CUDA configure and build succeed with Ninja and static CUDA runtime (`-fPIC` device library), accepting CUDA Toolkit 12.4 and newer.
- [ ] Windows MSVC CUDA configure and build continue to work with unchanged Win32 waitable-timer and thread-priority behavior.
- [ ] Both platforms support overriding the CUDA SM architecture (default `sm_89`) and optional `nvcc` host compiler without editing build files.
- [ ] OS-conditioned CMake presets cleanly separate test (`BUILD_TESTING=ON`) and release (`BUILD_TESTING=OFF`) builds for Windows and Linux.
