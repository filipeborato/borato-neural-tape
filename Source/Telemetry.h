#pragma once
#include <atomic>
#include "Neural/ModelFamily.h"

namespace nt1
{
enum class Backend
{
    cpu,
    preparing,
    gpu,
    unavailable
};

struct Telemetry
{
    std::atomic<float> akaiMix{0};
    std::atomic<float> input[2]{}, output[2]{};
    std::atomic<Backend> effective{Backend::cpu};
    std::atomic<Backend> gpu{Backend::unavailable};
    std::atomic<int> devices{0}, activeDevice{-1}, gpuJobs{0};
    std::atomic<bool> gpuCompiled{false};
    std::atomic<int> rate{0}, latency{0}, underruns{0};
    std::atomic<bool> fast{true}, hq{false};
};

struct Preferences
{
    std::atomic<Family> family{Family::chow};
    std::atomic<bool> requestGpu{false};
    std::atomic<int> device{0};
    std::atomic<unsigned> retry{0};
    std::atomic<uint32_t> transportSeed{1}; // Keeps tape motion different per instance and repeatable.
};
} // namespace nt1
