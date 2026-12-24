#pragma once
#include "CpuNeuralBackend.h"
#include "CudaDevice.h"
#include "../Parameters/Controls.h"
#include <memory>

namespace nt1
{
struct Frame
{
    Controls settings;
    bool hq = false, priming = false, unavailable = false;
    float akai = 0;
    float dry[2]{}, dryAligned[2]{}, neural[2]{}, correction[2]{};
    float neuralHq[2][2]{}, correctionHq[2][2]{};
};

class GpuPipeline
{
public:
    static constexpr int delay(int maximumBlock)
    {
        return frames * (3 + (std::clamp(maximumBlock, 1, 1024) + frames - 1) / frames);
    }
    const int latency;
    GpuPipeline(CpuNeuralBackend&, Telemetry&, const Preferences&, int maximumBlock);
    ~GpuPipeline();
    void reset() noexcept;
    void begin(bool request, bool hq, bool akai) noexcept;
    void push(int ch, float x) noexcept;
    void pushHq(int ch, float x0, float x1) noexcept;
    Frame exchange(Frame, int channels, bool offline) noexcept;

private:
    enum class Owner
    {
        idle,
        worker,
        completed
    };
    struct Slot
    {
        std::atomic<Owner> owner{Owner::idle};
        uint64_t sequence = 0, generation = 0;
        int device = -1;
        Job audio{};
    };

    struct Worker;
    const Preferences& preferences;
    CpuNeuralBackend& cpu;
    Telemetry& meters;
    Model models[4];
    HqModel modelsHq[4];
    Slot slots[16];
    Frame line[11 * frames]{};
    Slot* write = nullptr;
    Slot* read = nullptr;
    int position = 0, primed = 0;
    uint64_t sequence = 0, generation = 0;
    bool requested = false, high = false, physical = false;
    int requestedDevice = -1;
    std::unique_ptr<Worker> worker;
};
} // namespace nt1
