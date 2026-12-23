#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace nt1::param
{
using State = juce::AudioProcessorValueTreeState;
struct Knob
{
    const char* id;
    const char* layer;
    float minimum, maximum, initial;
};

inline constexpr Knob knobs[]{{"inputDb", "input", -12, 12, 0},   {"driveDb", "drive", -12, 12, 0},
                              {"bias", "bias", 0, 1, .5f},        {"mix", "mix", 0, 1, .5f},
                              {"outputDb", "output", -12, 12, 0}, {"wow", "wow", 0, 1, 0},
                              {"flutter", "flutter", 0, 1, 0},    {"hiss", "hiss", 0, 1, 0}};
inline constexpr auto speed = "tapeSpeed";
inline constexpr auto quality = "quality";
inline constexpr auto bypass = "bypass";

State::ParameterLayout layout();
juce::ValueTree migrate(juce::ValueTree);
} // namespace nt1::param
