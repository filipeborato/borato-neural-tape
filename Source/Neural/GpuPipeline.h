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
    // live marks real input. predicted marks a CUDA prediction already stored in y.
    bool live = false, hq = false, priming = false, predicted = false;
    float akai = 0;
    float dry[2]{}, dryAligned[2]{};
    float x[2][2]{}, y[2][2]{};
};

// Delays the audio and predicts it on the GPU meanwhile. The model input leaves the delay line together with
// its prediction, so the CPU computes only the batches that CUDA did not deliver.
class GpuPipeline
{
public:
    static constexpr int delay(int maximumBlock)
    {
        return frames * (3 + (std::clamp(maximumBlock, 1, 1024) + frames - 1) / frames);
    }
    const int latency;
    GpuPipeline(CpuNeuralBackend&, Telemetry&, const Preferences&, int rate, int maximumBlock);
    ~GpuPipeline();
    void reset() noexcept;
    Frame exchange(const Frame&, int channels, bool allowed) noexcept;

private:
    class Worker;
    enum class Owner
    {
        audio,
        worker,
        completed
    };
    struct Slot
    {
        std::atomic<Owner> owner{Owner::audio};
        std::atomic<uint64_t> sequence{0};
        uint64_t chain = 0;
        bool head = false, eligible = false;
        Job job{};
    };

    Slot& slot(uint64_t n) noexcept { return slots[n % std::size(slots)]; }
    void beginBatch(bool allowed) noexcept;
    void endBatch() noexcept;
    void start(uint64_t due) noexcept;
    void copyState(Job&, bool toCpu) noexcept;

    const Preferences& preferences;
    CpuNeuralBackend& cpu;
    Telemetry& meters;
    const int bank, batchesPerSecond;
    std::unique_ptr<Bank> weights;
    Slot slots[16];
    Frame line[11 * frames]{};
    // Audio thread only. A chain is a run of batches whose state continues on the GPU.
    Slot* reading = nullptr;
    int position = 0, sinceGpu = 0;
    uint64_t sequence = 16, first = 0, tail = 0;
    bool filling = false, active = false, joined = false;
    std::atomic<uint64_t> chain{0};
    std::shared_ptr<Worker> worker;
};
} // namespace nt1
