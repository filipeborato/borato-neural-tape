#pragma once
#include <algorithm>
#include <cmath>

namespace nt1
{
// Predict only the change relative to the GRU's training bias. See ML/calibrate_bias.py.
class BiasResponse
{
public:
    void prepare(int rate, bool isHq = false) noexcept
    {
        *this = {};
        hq = isHq;
        if (hq)
            first = rate == 88200 ? 0 : rate == 96000 ? 2 : 4;
        else
            first = rate == 44100 ? 0 : rate == 48000 ? 2 : 4;
    }

    float process(int channel, float x, float bias, float speed) noexcept
    {
        const float u = std::clamp(x, -1.4f, 1.4f);
        auto& v = features[channel];
        v[0] = u;
        v[1] = u / (1 + 8 * u * u);
        v[2] = u / (1 + 80 * u * u);
        constexpr float poles[]{.7f, .15f, .025f};
        for (int i = 3; i < 12; ++i)
            v[i] += poles[i / 3 - 1] * (v[i % 3] - v[i]);
        if (bias == .5f)
            return 0;
        // The knob runs against the teacher's control, so turning left brightens the sound as on Akai.
        const float position = (1 - std::clamp(bias, 0.f, 1.f)) * 4;
        const auto left = std::min(int(position), 3);
        const auto& table = hq ? coefficientsHq : coefficients;
        auto predict = [&](int profile)
        {
            const auto& weights = table[profile];
            float a = 0, b = 0;
            for (int i = 0; i < 12; ++i)
            {
                a += weights[left][i] * v[i];
                b += weights[left + 1][i] * v[i];
            }
            return a + (position - left) * (b - a);
        };
        if (speed == 1.f)
            return predict(first + 1);
        const float slow = predict(first);
        return speed == 0.f ? slow : slow + speed * (predict(first + 1) - slow);
    }

private:
    bool hq = false;
    int first = 0;
    float features[2][12]{};
    static constexpr float coefficients[6][5][12]{
#include "../../Models/Bias.inc"
    };
    static constexpr float coefficientsHq[6][5][12]{
#include "../../Models/BiasHQ.inc"
    };
};
} // namespace nt1
