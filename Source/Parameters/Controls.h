#pragma once
#include "ParameterLayout.h"

namespace nt1
{
struct Controls
{
    float input = 1, drive = 1, bias = .5f, mix = 0, output = 1;
    float wow = 0, flutter = 0, hiss = 0, speed = 1, quality = 0, bypass = 1;
};

struct Binding
{
    const char* id;
    float Controls::* field;
    bool gain = false;
};

inline constexpr Binding bindings[]{{"inputDb", &Controls::input, true},
                                    {"driveDb", &Controls::drive, true},
                                    {"bias", &Controls::bias},
                                    {"mix", &Controls::mix},
                                    {"outputDb", &Controls::output, true},
                                    {"wow", &Controls::wow},
                                    {"flutter", &Controls::flutter},
                                    {"hiss", &Controls::hiss},
                                    {param::speed, &Controls::speed},
                                    {param::quality, &Controls::quality},
                                    {param::bypass, &Controls::bypass}};

class Parameters
{
public:
    explicit Parameters(param::State& state)
    {
        for (size_t i = 0; i < std::size(bindings); ++i)
            values[i] = state.getRawParameterValue(bindings[i].id);
    }

    Controls read() const noexcept
    {
        Controls result;
        for (size_t i = 0; i < std::size(bindings); ++i)
        {
            const float v = values[i]->load(std::memory_order_relaxed);
            if (std::isfinite(v))
                result.*bindings[i].field = bindings[i].gain ? juce::Decibels::decibelsToGain(v) : v;
        }
        return result;
    }

private:
    std::atomic<float>* values[std::size(bindings)]{};
};
} // namespace nt1
