#pragma once
#include "INeuralBackend.h"
#include "Gru.h"

namespace nt1
{
inline constexpr int width = 16;
using Model = Weights<width>;

class CpuNeuralBackend final : public INeuralBackend
{
public:
    void prepare(int sampleRate) override;
    void reset() noexcept override;
    float process(int channel, float input, float speed) noexcept override;
    int getLatencySamples() const noexcept override { return 0; }
    Capabilities getCapabilities() const noexcept override { return {ready, ready, ready}; }
    Backend getStatus() const noexcept override { return ready ? Backend::cpu : Backend::unavailable; }

private:
    friend class GpuPipeline;
    struct Profile
    {
        Model weights{};
        Gru<width> channel[2], silent;
        float offset = 0;
        float run(int ch, float x) noexcept { return channel[ch].process(weights, x) - offset; }
    };
    Profile slow, fast;
    bool ready = false;
};
} // namespace nt1
