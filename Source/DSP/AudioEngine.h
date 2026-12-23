#pragma once
#include "../Parameters/Controls.h"
#include "../Neural/GpuPipeline.h"
#include "../Neural/BiasResponse.h"
#include "TapeNoise.h"
#include "TapeTransport.h"

namespace nt1
{
class AudioEngine
{
public:
    AudioEngine(Telemetry&, Preferences&);
    void prepare(int rate, int maximumBlock, Controls initial);
    void reset() noexcept;
    void process(juce::AudioBuffer<float>&, Controls, bool offline) noexcept;

private:
    void update(Controls, bool initialise) noexcept;
    Controls next() noexcept;

    Telemetry& meters;
    Preferences& preferences;
    CpuNeuralBackend cpu;
    std::unique_ptr<GpuPipeline> gpu;
    BiasResponse bias;
    TapeTransport transport;
    TapeNoise noise;
    juce::LinearSmoothedValue<float> smoothing[std::size(bindings)];
    float input[2]{}, output[2]{}, coefficient = 0;
    int rate = 0;
};
} // namespace nt1
