#include "CpuNeuralBackend.h"
#include <TapeWeights.h>
#include <cstring>
#include <bit>
#include <string>

namespace nt1
{
void CpuNeuralBackend::prepare(int rate)
{
    static_assert(std::endian::native == std::endian::little);
    static_assert(sizeof(Model) == (3 * width * width + 10 * width + 1) * 4);
    static_assert(sizeof(HqModel) == (3 * hqWidth * hqWidth + 10 * hqWidth + 1) * 4);
    auto loadProfile = [rate]<int N>(Profile<N>& profile, Family family, bool fastSpeed)
    {
        constexpr bool hq = N == hqWidth;
        const auto name = std::string(hq ? "nt1-hq-" : "nt1-") + (family == Family::akai ? "akai-" : "") +
                          std::to_string(hq ? 2 * rate : rate) + (fastSpeed ? "-7.5.bin" : "-3.75.bin");
        int resourceIndex = 0;
        while (resourceIndex < TapeWeights::namedResourceListSize &&
               name != TapeWeights::originalFilenames[resourceIndex])
            ++resourceIndex;
        if (resourceIndex == TapeWeights::namedResourceListSize)
            return false;
        int bytes = 0;
        const auto* data =
            TapeWeights::getNamedResource(TapeWeights::namedResourceList[resourceIndex], bytes);
        if (data == nullptr || bytes != sizeof(Weights<N>))
            return false;
        std::memcpy(&profile.weights, data, sizeof(Weights<N>));
        const auto values =
            std::bit_cast<std::array<float, sizeof(Weights<N>) / sizeof(float)>>(profile.weights);
        if (!std::all_of(values.begin(), values.end(), [](float x) { return std::isfinite(x); }))
            return false;
        constexpr int warmupSamples = hq ? 16384 : 8192;
        profile.silent = {};
        for (int i = 0; i < warmupSamples; ++i)
            profile.offset = profile.silent.process(profile.weights, 0);
        return std::isfinite(profile.offset);
    };

    ready = loadProfile(chow.slow, Family::chow, false) && loadProfile(chow.fast, Family::chow, true);
    hqReady = loadProfile(chowHq.slow, Family::chow, false) && loadProfile(chowHq.fast, Family::chow, true);
    akaiReady[0][0] = loadProfile(akai.slow, Family::akai, false);
    akaiReady[0][1] = loadProfile(akai.fast, Family::akai, true);
    akaiReady[1][0] = loadProfile(akaiHq.slow, Family::akai, false);
    akaiReady[1][1] = loadProfile(akaiHq.fast, Family::akai, true);
    reset();
}

void CpuNeuralBackend::reset() noexcept
{
    for (auto* p : {&chow.slow, &chow.fast, &akai.slow, &akai.fast})
        for (auto& channel : p->channel)
            channel = p->silent;
    for (auto* p : {&chowHq.slow, &chowHq.fast, &akaiHq.slow, &akaiHq.fast})
        for (auto& channel : p->channel)
            channel = p->silent;
}

float CpuNeuralBackend::process(int ch, float x, float speed) noexcept
{
    if (!ready)
        return x;
    // Both histories follow the same input so automated speed changes can crossfade.
    const float a = chow.slow.run(ch, x);
    const float b = chow.fast.run(ch, x);
    return a + speed * (b - a);
}

float CpuNeuralBackend::processHq(int ch, float x, float speed) noexcept
{
    if (!hqReady)
        return x;
    const float a = chowHq.slow.run(ch, x);
    const float b = chowHq.fast.run(ch, x);
    return a + speed * (b - a);
}

float CpuNeuralBackend::processAkai(int ch, float x, float speed, bool hq) noexcept
{
    const auto blend = [&](auto& pair)
    {
        const float b = pair.fast.run(ch, x);
        if (!akaiReady[hq][0])
            return b;
        const float a = pair.slow.run(ch, x);
        return a + speed * (b - a);
    };
    return hq ? blend(akaiHq) : blend(akai);
}
} // namespace nt1
