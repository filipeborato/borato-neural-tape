#pragma once
#include <array>
#include <cmath>
#include <numbers>

namespace nt1
{
class TapeTransport
{
public:
    void prepare(int rate) noexcept
    {
        *this = {};
        samplesPerSecond = rate;
    }

    void advance(float wow, float flutter, float speed) noexcept
    {
        head = (head + 1) % size;
        phase += (.4 + .4 * speed) / samplesPerSecond;
        if (phase >= 1)
            phase -= 1;
        const double angle = phase * 2 * std::numbers::pi;
        const double lag = samplesPerSecond *
                           (.002 * wow * (1 + std::sin(angle)) + .0002 * flutter * (1 + std::sin(9 * angle)));
        tap = (head + size - int(lag)) % size;
        fraction = float(lag - int(lag));
    }

    float process(int ch, float x) noexcept
    {
        auto& line = samples[ch];
        line[head] = x;
        return line[tap] + fraction * (line[(tap + size - 1) % size] - line[tap]);
    }

private:
    static constexpr int size = 512; // 4.4 ms at up to 96 kHz.
    float samples[2][size]{};
    int head = 0, tap = 0;
    double phase = 0, samplesPerSecond = 48000;
    float fraction = 0;
};
} // namespace nt1
