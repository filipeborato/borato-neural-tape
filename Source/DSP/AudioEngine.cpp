#include "AudioEngine.h"

namespace nt1
{
AudioEngine::AudioEngine(Telemetry& t, Preferences& p) : meters(t), preferences(p)
{
#ifdef NT1_CUDA
    meters.gpuCompiled = true;
#endif
}

void AudioEngine::prepare(int sampleRate, int maximumBlock, Controls initial)
{
    gpu.reset();
    meters.gpu = Backend::unavailable;
    meters.activeDevice = -1;
    meters.devices = 0;
    meters.underruns = meters.mismatches = meters.gpuJobs = 0;
    rate = sampleRate;
    cpu.prepare(rate);
    meters.rate = rate;
#ifdef NT1_CUDA
    if (cpu.getCapabilities().validRate)
        gpu = std::make_unique<GpuPipeline>(cpu, meters, preferences, maximumBlock);
#endif
    meters.latency = gpu ? gpu->latency : cpu.getLatencySamples();
    meters.effective = cpu.getStatus();
    meters.fast = initial.speed > .5f;
    coefficient = rate > 0 ? float(1 - std::exp(-10. / rate)) : 1.f;
    update(initial, true);
    reset();
}

void AudioEngine::reset() noexcept
{
    cpu.reset();
    if (gpu)
        gpu->reset();
    bias.prepare(rate);
    transport.prepare(rate);
    noise = {};
    for (int ch = 0; ch < 2; ++ch)
    {
        input[ch] = output[ch] = 0;
        meters.input[ch] = meters.output[ch] = 0;
    }
}

void AudioEngine::update(Controls c, bool initialise) noexcept
{
    for (size_t i = 0; i < std::size(bindings); ++i)
    {
        const float value = c.*bindings[i].field;
        if (initialise)
        {
            smoothing[i].reset(std::max(1, rate), .02);
            smoothing[i].setCurrentAndTargetValue(value);
        }
        else
            smoothing[i].setTargetValue(value);
    }
}

Controls AudioEngine::next() noexcept
{
    Controls result;
    for (size_t i = 0; i < std::size(bindings); ++i)
        result.*bindings[i].field = smoothing[i].getNextValue();
    return result;
}

void AudioEngine::process(juce::AudioBuffer<float>& buffer, Controls target, bool offline) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = buffer.getNumChannels();
    if (channels < 1 || channels > 2 || !cpu.getCapabilities().validRate)
        return;
    update(target, false);
    auto data = buffer.getArrayOfWritePointers();
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        Frame frame;
        frame.settings = next();
        if (gpu)
            gpu->begin(!offline && preferences.requestGpu.load(std::memory_order_relaxed));
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto& c = frame.settings;
            const float raw = data[ch][i];
            const float dry = frame.dry[ch] = std::isfinite(raw) ? raw : 0.f;
            const float x = std::clamp(dry * c.input * c.drive, -2.f, 2.f);
            if (gpu)
                gpu->push(ch, x);
            frame.neural[ch] = cpu.process(ch, x, c.speed);
            frame.correction[ch] = bias.process(ch, x, c.bias, c.speed);
            input[ch] += coefficient * (std::abs(dry) - input[ch]);
        }
        if (gpu)
            frame = gpu->exchange(frame, channels, offline);
        const auto& c = frame.settings;
        transport.advance(c.wow, c.flutter, c.speed);
        for (int ch = 0; ch < channels; ++ch)
        {
            const float dry = frame.dry[ch];
            const float wet = transport.process(ch, frame.neural[ch] + frame.correction[ch]) / c.drive +
                              c.hiss * noise.next(ch);
            const float mix = std::lerp(dry, wet, c.mix) * c.output;
            const float result = std::lerp(mix, dry, c.bypass);
            data[ch][i] = std::isfinite(result) ? result : dry;
            output[ch] += coefficient * (std::abs(data[ch][i]) - output[ch]);
        }
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        meters.input[ch].store(input[std::min(ch, channels - 1)], std::memory_order_relaxed);
        meters.output[ch].store(output[std::min(ch, channels - 1)], std::memory_order_relaxed);
    }
    meters.fast = target.speed > .5f;
}
} // namespace nt1
