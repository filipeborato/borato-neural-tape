#include "CpuNeuralBackend.h"
#include <TapeWeights.h>
#include <cstring>
#include <bit>

namespace nt1
{
void CpuNeuralBackend::prepare(int rate)
{
    static_assert(std::endian::native == std::endian::little);
    static_assert(sizeof(Model) == (3 * width * width + 10 * width + 1) * 4);
    static_assert(sizeof(HqModel) == (3 * hqWidth * hqWidth + 10 * hqWidth + 1) * 4);
    ready = hqReady = false;
    const int index = rate == 44100 ? 0 : rate == 48000 ? 2 : rate == 96000 ? 4 : -1;
    if (index < 0)
        return;

    auto loadProfile = []<int N>(Profile<N>& profile, int resourceIndex, int warmupSamples)
    {
        if (resourceIndex < 0 || resourceIndex >= TapeWeights::namedResourceListSize)
            return false;
        int bytes = 0;
        const auto* data =
            TapeWeights::getNamedResource(TapeWeights::namedResourceList[resourceIndex], bytes);
        if (data == nullptr || bytes != sizeof(Weights<N>))
            return false;
        std::memcpy(&profile.weights, data, sizeof(Weights<N>));
        profile.silent = {};
        for (int i = 0; i < warmupSamples; ++i)
            profile.offset = profile.silent.process(profile.weights, 0);
        return true;
    };

    if (!loadProfile(slow, index, 8192) || !loadProfile(fast, index + 1, 8192))
        return;
    ready = true;
    hqReady = loadProfile(slowHq, 6 + index, 16384) && loadProfile(fastHq, 7 + index, 16384);
    reset();
}

void CpuNeuralBackend::reset() noexcept
{
    for (auto* p : {&slow, &fast})
        for (auto& channel : p->channel)
            channel = p->silent;
    for (auto* p : {&slowHq, &fastHq})
        for (auto& channel : p->channel)
            channel = p->silent;
}

float CpuNeuralBackend::process(int ch, float x, float speed) noexcept
{
    if (!ready)
        return x;
    // Both histories follow the same input so automated speed changes can crossfade.
    const float a = slow.run(ch, x);
    const float b = fast.run(ch, x);
    return a + speed * (b - a);
}

float CpuNeuralBackend::processHq(int ch, float x, float speed) noexcept
{
    if (!hqReady)
        return process(ch, x, speed);
    const float a = slowHq.run(ch, x);
    const float b = fastHq.run(ch, x);
    return a + speed * (b - a);
}
} // namespace nt1
