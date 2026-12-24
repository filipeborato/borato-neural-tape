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
    bool supportsAkai(bool hq, bool fastSpeed) const noexcept { return akaiReady[hq][fastSpeed]; }
    float processAkai(int channel, float input, float speed, bool hq) noexcept;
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
    template <int N> struct Pair
    {
        Profile<N> slow, fast;
    };
    // Speed used to mix a family. A lone 7.5 IPS pack is never blended with an empty one.
    float akaiSpeed(float speed, bool hq) const noexcept { return akaiReady[hq][0] ? speed : 1.f; }
    Pair<width> chow, akai;
    Pair<hqWidth> chowHq, akaiHq;
    bool akaiReady[2][2]{};
    bool ready = false, hqReady = false;
};
} // namespace nt1
