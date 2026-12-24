#pragma once
#include "INeuralBackend.h"
#include "Gru.h"

namespace nt1
{
inline constexpr int width = 16;
inline constexpr int hqWidth = 32;
using Model = Weights<width>;
using HqModel = Weights<hqWidth>;

class CpuNeuralBackend final : public INeuralBackend
{
public:
    void prepare(int sampleRate) override;
    void reset() noexcept override;
    float process(int channel, float input, float speed) noexcept override;
    float processHq(int channel, float input, float speed) noexcept;
    bool supportsAkai(bool hq) const noexcept { return hq ? akaiHqReady : akaiReady; }
    float processAkai(int ch, float x, bool hq) noexcept { return hq ? akaiHq.run(ch, x) : akai.run(ch, x); }
    int getLatencySamples() const noexcept override { return 0; }
    Capabilities getCapabilities() const noexcept override { return {ready, ready, ready, hqReady}; }
    Backend getStatus() const noexcept override { return ready ? Backend::cpu : Backend::unavailable; }

private:
    friend class GpuPipeline;
    template <int N> struct Profile
    {
        Weights<N> weights{};
        Gru<N> channel[2], silent;
        float offset = 0;
        float run(int ch, float x) noexcept { return channel[ch].process(weights, x) - offset; }
    };
    Profile<width> slow, fast, akai;
    Profile<hqWidth> slowHq, fastHq, akaiHq;
    bool akaiReady = false, akaiHqReady = false;
    bool ready = false, hqReady = false;
};
} // namespace nt1
