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
    ready = false;
    const int index = rate == 44100 ? 0 : rate == 48000 ? 2 : rate == 96000 ? 4 : -1;
    if (index < 0)
        return;
    int resource = index;
    for (auto* profile : {&slow, &fast})
    {
        int bytes = 0;
        const auto* data = TapeWeights::getNamedResource(TapeWeights::namedResourceList[resource++], bytes);
        if (data == nullptr || bytes != sizeof(Model))
            return;
        std::memcpy(&profile->weights, data, sizeof(Model));
        profile->silent = {};
        // The 96 kHz profiles still drift after 1024 samples of silence.
        for (int i = 0; i < 8192; ++i)
            profile->offset = profile->silent.process(profile->weights, 0);
    }
    ready = true;
    reset();
}

void CpuNeuralBackend::reset() noexcept
{
    for (auto* p : {&slow, &fast})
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
} // namespace nt1
