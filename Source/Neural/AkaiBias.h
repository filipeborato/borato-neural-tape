#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace nt1
{
// Modelled Bias for Akai, relative to the captured centre. The knob spans -5 to +5 dB of the published
// Maxell UD50/35 curves in validation/akai-bias-curves.json. It is not a measurement of the recorder.
class AkaiBias
{
public:
    void prepare(int rate) noexcept
    {
        *this = {};
        // One-pole split midway between the published 400 Hz and 10 kHz points at 7.5 IPS. Recording loss
        // follows wavelength, so the same split sits an octave lower at 3.75 IPS.
        for (int fast = 0; fast < 2; ++fast)
        {
            const double g = std::tan(std::numbers::pi * (fast ? 2000. : 1000.) / std::max(rate, 8000));
            corner[fast] = float(g / (1 + g));
        }
        const double g = std::tan(std::numbers::pi * 1200. / std::max(rate, 8000));
        spread = float(g / (1 + g));
        for (int i = 0; i < points; ++i)
        {
            low[i] = std::pow(10.f, lowDb[i] / 20);
            high[i] = std::pow(10.f, highDb[i] / 20);
        }
    }

    // Returns the correction to add to the captured prediction y.
    float process(int channel, float y, float bias, float speed) noexcept
    {
        const float position = std::clamp(bias, 0.f, 1.f) * (points - 1);
        const int i = std::min(int(position), points - 2);
        const auto read = [&](const float* table)
        { return table[i] + (position - float(i)) * (table[i + 1] - table[i]); };
        const float u = y / reference;
        const float cube = u * u * u / ((1 + u * u) * (1 + u * u));
        // The packs learned different third-harmonic phases. An all-pass keeps the added harmonic near
        // quadrature, so it raises distortion on every pack instead of cancelling it on some.
        const float a = spread * (cube - shaped[channel]);
        const float lag = shaped[channel] + a;
        shaped[channel] = lag + a;
        const float x = y - reference * read(harmonic) * (2 * lag - cube);
        const float g = corner[0] + speed * (corner[1] - corner[0]);
        const float v = g * (x - state[channel]);
        const float bass = state[channel] + v;
        state[channel] = bass + v;
        if (bias == .5f)
            return 0;
        return read(low) * bass + read(high) * (x - bass) - y;
    }

private:
    static constexpr int points = 11;
    // Smoothed curve readings relative to 0 dB bias.
    static constexpr float lowDb[points]{-2.17f, -1.1f, -.42f,  -.04f, .09f,  0,
                                         -.3f,   -.84f, -1.65f, -2.8f, -4.38f};
    static constexpr float highDb[points]{3.31f,  3.11f,  2.65f,  1.97f,  1.09f, 0,
                                          -1.28f, -2.77f, -4.46f, -6.39f, -8.57f};
    // Quadrature amount that lifts the nominal 1.8 percent third harmonic to the published value,
    // after the shaper's own loss of fundamental and the treble shelf.
    // ponytail: over-bias adds none. Removing captured distortion would need a model trained at that bias.
    static constexpr float harmonic[points]{0.951f, 0.843f, 0.715f, 0.563f, 0.367f, 0, 0, 0, 0, 0, 0};
    // ponytail: at this output level the 48 kHz STD pack reaches the published nominal distortion. The
    // capture has no flux reference, so adjust this if a calibrated level ever becomes available.
    static constexpr float reference = .4f;
    float low[points]{}, high[points]{}, corner[2]{}, state[2]{}, shaped[2]{}, spread = 0;
};
} // namespace nt1
