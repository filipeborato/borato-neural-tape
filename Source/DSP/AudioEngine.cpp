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
    maxBlockSize = std::max(1, maximumBlock);
    cpu.prepare(rate);
    meters.rate = rate;
#ifdef NT1_CUDA
    if (cpu.getCapabilities().validRate)
        gpu = std::make_unique<GpuPipeline>(cpu, meters, preferences, maxBlockSize);
#endif
    oversampler = std::make_unique<juce::dsp::Oversampling<float>>(
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    dryOversampler = std::make_unique<juce::dsp::Oversampling<float>>(
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    oversampler->initProcessing(size_t(maxBlockSize));
    dryOversampler->initProcessing(size_t(maxBlockSize));
    osInputBuffer.setSize(2, maxBlockSize, false, false, true);
    osDryBuffer.setSize(2, maxBlockSize, false, false, true);
    frameRing.resize(size_t(maxBlockSize));

    activeHq = initial.quality > .5f && cpu.getCapabilities().hq;
    meters.latency = gpu ? gpu->latency : cpu.getLatencySamples();
    meters.effective = cpu.getStatus();
    meters.fast = initial.speed > .5f;
    meters.hq = activeHq;
    coefficient = rate > 0 ? float(1 - std::exp(-10. / rate)) : 1.f;
    update(initial, true);
    reset();
}

void AudioEngine::reset() noexcept
{
    cpu.reset();
    if (gpu)
        gpu->reset();
    bias.prepare(rate, false);
    biasHq.prepare(rate * 2, true);
    if (oversampler)
        oversampler->reset();
    if (dryOversampler)
        dryOversampler->reset();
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
    const bool hq = target.quality > .5f && cpu.getCapabilities().hq;
    if (hq != activeHq)
    {
        activeHq = hq;
        if (oversampler)
            oversampler->reset();
        if (dryOversampler)
            dryOversampler->reset();
    }
    update(target, false);
    if (hq)
        processHq(buffer, offline);
    else
        processStd(buffer, offline);

    for (int ch = 0; ch < 2; ++ch)
    {
        meters.input[ch].store(input[std::min(ch, channels - 1)], std::memory_order_relaxed);
        meters.output[ch].store(output[std::min(ch, channels - 1)], std::memory_order_relaxed);
    }
    meters.fast = target.speed > .5f;
    meters.hq = activeHq;
}

void AudioEngine::processStd(juce::AudioBuffer<float>& buffer, bool offline) noexcept
{
    const int channels = buffer.getNumChannels();
    auto data = buffer.getArrayOfWritePointers();
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        Frame frame;
        frame.settings = next();
        if (gpu)
            gpu->begin(!offline && preferences.requestGpu.load(std::memory_order_relaxed), false);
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
}

void AudioEngine::processHq(juce::AudioBuffer<float>& buffer, bool offline) noexcept
{
    const int channels = buffer.getNumChannels();
    const int totalSamples = buffer.getNumSamples();
    auto data = buffer.getArrayOfWritePointers();

    for (int offset = 0; offset < totalSamples;)
    {
        const int chunk = std::min(totalSamples - offset, maxBlockSize);
        for (int i = 0; i < chunk; ++i)
        {
            auto& f = frameRing[size_t(i)];
            f = {};
            f.hq = true;
            f.settings = next();
            for (int ch = 0; ch < channels; ++ch)
            {
                const float raw = data[ch][offset + i];
                const float dry = f.dry[ch] = std::isfinite(raw) ? raw : 0.f;
                osDryBuffer.setSample(ch, i, dry);
                osInputBuffer.setSample(ch, i, dry * f.settings.input * f.settings.drive);
                input[ch] += coefficient * (std::abs(dry) - input[ch]);
            }
        }

        juce::dsp::AudioBlock<float> inputBlock(osInputBuffer.getArrayOfWritePointers(), size_t(channels),
                                                size_t(chunk));
        juce::dsp::AudioBlock<float> dryBlock(osDryBuffer.getArrayOfWritePointers(), size_t(channels),
                                              size_t(chunk));
        auto upBlock = oversampler->processSamplesUp(inputBlock);
        dryOversampler->processSamplesUp(dryBlock);
        dryOversampler->processSamplesDown(dryBlock);

        for (int i = 0; i < chunk; ++i)
        {
            auto& f = frameRing[size_t(i)];
            if (gpu)
                gpu->begin(!offline && preferences.requestGpu.load(std::memory_order_relaxed), true);
            for (int ch = 0; ch < channels; ++ch)
            {
                f.dryAligned[ch] = osDryBuffer.getSample(ch, i);
                const float x0 = std::clamp(upBlock.getSample(ch, size_t(2 * i)), -2.f, 2.f);
                const float x1 = std::clamp(upBlock.getSample(ch, size_t(2 * i + 1)), -2.f, 2.f);
                if (gpu)
                    gpu->pushHq(ch, x0, x1);
                f.neuralHq[ch][0] = cpu.processHq(ch, x0, f.settings.speed);
                f.neuralHq[ch][1] = cpu.processHq(ch, x1, f.settings.speed);
                f.correctionHq[ch][0] = biasHq.process(ch, x0, f.settings.bias, f.settings.speed);
                f.correctionHq[ch][1] = biasHq.process(ch, x1, f.settings.bias, f.settings.speed);
            }
            if (gpu)
                f = gpu->exchange(f, channels, offline);
            for (int ch = 0; ch < channels; ++ch)
            {
                upBlock.setSample(ch, size_t(2 * i), f.neuralHq[ch][0] + f.correctionHq[ch][0]);
                upBlock.setSample(ch, size_t(2 * i + 1), f.neuralHq[ch][1] + f.correctionHq[ch][1]);
            }
        }

        oversampler->processSamplesDown(inputBlock);

        for (int i = 0; i < chunk; ++i)
        {
            const auto& f = frameRing[size_t(i)];
            const auto& c = f.settings;
            transport.advance(c.wow, c.flutter, c.speed);
            for (int ch = 0; ch < channels; ++ch)
            {
                const float dryRaw = f.dry[ch];
                const float dryMix = f.dryAligned[ch];
                const float wet =
                    transport.process(ch, osInputBuffer.getSample(ch, i)) / c.drive + c.hiss * noise.next(ch);
                const float mixed = std::lerp(dryMix, wet, c.mix) * c.output;
                const float result = std::lerp(mixed, dryRaw, c.bypass);
                data[ch][offset + i] = std::isfinite(result) ? result : dryRaw;
                output[ch] += coefficient * (std::abs(data[ch][offset + i]) - output[ch]);
            }
        }
        offset += chunk;
    }
}
} // namespace nt1
