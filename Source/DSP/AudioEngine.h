#pragma once
#include "../Parameters/Controls.h"
#include "../Neural/GpuPipeline.h"
#include "../Neural/BiasResponse.h"
#include "TapeNoise.h"
#include "TapeTransport.h"
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <vector>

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
    void processStd(juce::AudioBuffer<float>&, bool offline) noexcept;
    void processHq(juce::AudioBuffer<float>&, bool offline) noexcept;

    Telemetry& meters;
    Preferences& preferences;
    CpuNeuralBackend cpu;
    std::unique_ptr<GpuPipeline> gpu;
    BiasResponse bias, biasHq;
    TapeTransport transport;
    TapeNoise noise;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler, dryOversampler;
    juce::AudioBuffer<float> osInputBuffer, osDryBuffer;
    std::vector<Frame> frameRing;
    juce::LinearSmoothedValue<float> smoothing[std::size(bindings)];
    float input[2]{}, output[2]{}, coefficient = 0;
    int rate = 0, maxBlockSize = 0;
    bool activeHq = false;
};
} // namespace nt1
