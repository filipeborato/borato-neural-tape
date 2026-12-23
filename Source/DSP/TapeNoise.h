#pragma once
#include <cstdint>

namespace nt1
{
class TapeNoise
{
public:
    float next(int channel) noexcept
    {
        auto& x = state[channel];
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return .001f * (float(x) / 2147483648.f - 1.f);
    }

private:
    uint32_t state[2]{9123, 5371};
};
} // namespace nt1
