#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <numbers>

namespace nt1
{
// One rotating part or noise band of the recorder, heard between its record and playback heads.
struct Part
{
    float hz, percent, fade, width;
};
#include "TransportModel.inc"
inline constexpr float flutterFrom = 6; // Hz

// Speed error relative to the measured recorder: 1 at the middle of the knob, 8 at the end.
inline float transportDepth(float knob) noexcept
{
    return 8 * knob * knob * knob;
}

// Converts a knob saved before XML v7 or preset v3, when two sines moved the tape, to the same RMS speed
// error.
inline float convertTransportKnob(float old, bool flutter, bool fast) noexcept
{
    constexpr float pi = std::numbers::pi_v<float>;
    const float rate = fast ? .8f : .4f;
    const float percent = 100 * (flutter ? .0002f * 9 : .002f) * 2 * pi * rate / std::sqrt(2.f) * old;
    float power = 0;
    for (const auto& part : fast ? fastParts : slowParts)
        if ((part.hz >= flutterFrom) == flutter)
            power += part.percent * part.percent;
    return std::clamp(std::cbrt(percent / std::sqrt(power) / 8), 0.f, 1.f);
}

class TapeTransport
{
public:
    void prepare(int sampleRate, uint32_t instanceSeed) noexcept
    {
        *this = {};
        rate = std::max(1, sampleRate);
        random = seed = instanceSeed ? instanceSeed : 1;
        center = .004f * float(rate);
        fadeStep = 1 / (.02f * float(rate));
        settle = 1 - std::exp(-interval / (.05f * float(rate)));
        start(slow, slowParts);
        start(fast, fastParts);
    }

    uint32_t getSeed() const noexcept { return seed; }
    // Samples behind the input, without the interpolator. Zero while the knobs are off.
    float getDelay() const noexcept { return engaged > 0 ? lag : 0; }

    void advance(float wow, float flutter, float mix, float speed) noexcept
    {
        head = (head + 1) & (size - 1);
        const bool wanted = (wow > 0 || flutter > 0) && mix > 0;
        if (!wanted && engaged <= 0 && gain[0] <= 0 && gain[1] <= 0)
        {
            fresh = false;
            countdown = 0;
            return;
        }
        if (--countdown <= 0)
        {
            countdown = interval;
            // Mix at zero must stay dry, so motion fades out below 10%.
            const float audible = std::min(1.f, mix * 10);
            const float target[2]{transportDepth(wow) * audible, transportDepth(flutter) * audible};
            for (int i = 0; i < 2; ++i)
            {
                gain[i] += (fresh ? 1.f : settle) * (target[i] - gain[i]);
                if (std::abs(target[i] - gain[i]) < 1e-4f)
                    gain[i] = target[i];
            }
            const float next = limit(float(rate) * float((1 - speed) * move(slow) + speed * move(fast)));
            if (engaged <= 0)
                lag = next;
            step = (next - lag) / interval;
        }
        lag += step;
        const bool moving = wanted || gain[0] > 0 || gain[1] > 0;
        engaged = fresh ? 1.f : std::clamp(engaged + (moving ? fadeStep : -fadeStep), 0.f, 1.f);
        fresh = false;

        const int whole = int(lag);
        const float position = (lag - float(whole)) * phases;
        const int row = std::min(int(position), phases - 1);
        const float between = position - float(row);
        const auto& table = coefficients();
        for (int i = 0; i < taps; ++i)
            kernel[size_t(i)] = table[size_t(row)][size_t(i)] +
                                between * (table[size_t(row + 1)][size_t(i)] - table[size_t(row)][size_t(i)]);
        // The line is stored twice, so the window never wraps.
        first = (head - whole - taps / 2) & (size - 1);
    }

    float process(int ch, float x) noexcept
    {
        auto& line = samples[ch];
        line[head] = line[head + size] = x;
        if (engaged <= 0)
            return x;
        float y = 0;
        for (int i = 0; i < taps; ++i)
            y += line[first + i] * kernel[size_t(i)];
        return engaged >= 1 ? y : x + engaged * (y - x);
    }

    // Builds the interpolator outside the audio thread.
    static void warmUp() { coefficients(); }

private:
    static constexpr int size = 1024; // Over 10 ms at 96 kHz.
    static constexpr int taps = 16, phases = 256, interval = 16;
    using Table = std::array<std::array<float, taps>, phases + 1>;

    struct Motion
    {
        double cosine, sine, turnCosine, turnSine;
        float amplitude, steady, spread, keep, feed;
        float noise[2][2];
        int knob;
    };

    // Rows hold the fraction of a sample behind the input, with the oldest sample first.
    static const Table& coefficients()
    {
        static const Table table = []
        {
            auto bessel = [](double x)
            {
                double sum = 1, term = 1;
                for (int k = 1; k < 30; ++k)
                    sum += term *= x * x / (4. * k * k);
                return sum;
            };
            Table result{};
            for (int row = 0; row <= phases; ++row)
            {
                double weights[taps], total = 0;
                for (int i = 0; i < taps; ++i)
                {
                    const double t = i - taps / 2 + double(row) / phases;
                    const double edge = t / (taps / 2);
                    const double angle = std::numbers::pi * t;
                    weights[i] = (std::abs(t) < 1e-12 ? 1. : std::sin(angle) / angle) *
                                 bessel(6 * std::sqrt(std::max(0., 1 - edge * edge)));
                    total += weights[i];
                }
                for (int i = 0; i < taps; ++i)
                    result[size_t(row)][size_t(i)] = float(weights[i] / total);
            }
            return result;
        }();
        return table;
    }

    float uniform() noexcept // Between -1 and 1.
    {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        return float(random) / 2147483648.f - 1.f;
    }

    template <size_t count>
    void start(std::array<Motion, count>& motions, const Part (&parts)[count]) noexcept
    {
        const double controlRate = double(rate) / interval;
        for (size_t i = 0; i < count; ++i)
        {
            const auto& part = parts[i];
            auto& m = motions[i];
            const double omega = 2 * std::numbers::pi * part.hz;
            const double phase = std::numbers::pi * uniform();
            m.cosine = std::cos(phase);
            m.sine = std::sin(phase);
            m.turnCosine = std::cos(omega / controlRate);
            m.turnSine = std::sin(omega / controlRate);
            // Speed error in percent RMS becomes a delay swing in seconds.
            m.amplitude = float(part.percent / 100 * std::sqrt(2.) / omega);
            m.steady = part.fade < 0 ? 0.f : 1 / std::sqrt(1 + 2 * part.fade * part.fade);
            m.spread = part.fade < 0 ? std::sqrt(.5f) : part.fade * m.steady;
            const double a = std::exp(-2 * std::numbers::pi * part.width / controlRate);
            m.keep = float(a);
            // Two one-pole stages on uniform noise, scaled to unit variance.
            m.feed = float(std::sqrt(3 * std::pow(1 - a * a, 3) / (1 + a * a)));
            m.knob = part.hz >= flutterFrom ? 1 : 0;
            for (auto& axis : m.noise)
            {
                axis[1] = uniform() * std::sqrt(3.f);
                axis[0] = (1 - m.keep) * axis[1];
            }
        }
    }

    template <size_t count> double move(std::array<Motion, count>& motions) noexcept
    {
        double delay = 0;
        for (auto& m : motions)
        {
            const double cosine = m.cosine * m.turnCosine - m.sine * m.turnSine;
            m.sine = m.sine * m.turnCosine + m.cosine * m.turnSine;
            m.cosine = cosine;
            for (auto& axis : m.noise)
            {
                axis[0] = m.keep * axis[0] + m.feed * uniform();
                axis[1] = m.keep * axis[1] + axis[0];
            }
            delay += gain[m.knob] * m.amplitude *
                     ((m.steady + m.spread * m.noise[0][1]) * m.cosine - m.spread * m.noise[1][1] * m.sine);
        }
        return delay;
    }

    // Rounds off the rare swing beyond three quarters of the room around the center.
    float limit(float swing) const noexcept
    {
        const float room = center - taps, knee = .75f * room, over = std::abs(swing) - knee;
        if (over > 0)
            swing = std::copysign(knee + (room - knee) * std::tanh(over / (room - knee)), swing);
        return center + swing;
    }

    float samples[2][2 * size]{};
    std::array<Motion, std::size(slowParts)> slow{};
    std::array<Motion, std::size(fastParts)> fast{};
    std::array<float, taps> kernel{};
    float gain[2]{};
    float center = 0, lag = 0, step = 0, engaged = 0, fadeStep = 0, settle = 1;
    int head = 0, first = 0, countdown = 0, rate = 48000;
    uint32_t random = 1, seed = 1;
    bool fresh = true;
};
} // namespace nt1
