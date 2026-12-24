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
    for (bool hq : {false, true})
        for (bool fast : {false, true})
            meters.akai[hq][fast] = cpu.supportsAkai(hq, fast);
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
    familyMix.reset(std::max(1, rate), .02);
    select(initial, true);
    update(initial, true);
    reset();
}

void AudioEngine::reset() noexcept
{
    firstBlock = true;
    cpu.reset();
    if (gpu)
        gpu->reset();
    bias.prepare(rate, false);
    biasHq.prepare(rate * 2, true);
    akaiBias.prepare(rate);
    akaiBiasHq.prepare(rate * 2);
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
    {
        const auto field = bindings[i].field;
        result.*field =
            holdDry && warmup > 0 && field == &Controls::bypass ? 1.f : smoothing[i].getNextValue();
    }
    return result;
}

void AudioEngine::select(Controls& c, bool initialise) noexcept
{
    const bool akai = preferences.family == Family::akai;
    const bool wasDry = drySettled;
    missing = !cpu.getCapabilities().validRate || (akai && !cpu.supportsAkai(activeHq, c.speed > .5f));
    if (missing)
        c.bypass = 1.f;
    if (initialise)
    {
        warmup = 0;
        holdDry = false;
        wantAkai = akai;
        familyMix.setCurrentAndTargetValue(akai ? 1.f : 0.f);
        meters.akaiMix = familyMix.getCurrentValue();
        drySettled = missing;
        meters.dry = missing;
    }
    else
    {
        if (akai != wantAkai)
        {
            wantAkai = akai;
            const float target = akai ? 1.f : 0.f;
            // Prime only the incoming family on live input. Reversals keep both histories.
            // A missing profile keeps the old family until the 20 ms dry fade has finished.
            const int hold = missing ? std::max(256, int(rate * .02) + 1) : 256;
            warmup = !familyMix.isSmoothing() && familyMix.getCurrentValue() != target ? hold : 0;
            holdDry = wasDry && !missing;
            if (holdDry)
                familyMix.setCurrentAndTargetValue(target);
            else if (!warmup)
                familyMix.setTargetValue(target);
        }
    }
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
        if (hq && oversampler)
            oversampler->reset();
        if (dryOversampler)
            dryOversampler->reset();
    }
    select(target, firstBlock);
    update(target, firstBlock);
    firstBlock = false;
    render(buffer, offline);

    for (int ch = 0; ch < 2; ++ch)
    {
        meters.input[ch].store(input[std::min(ch, channels - 1)], std::memory_order_relaxed);
        meters.output[ch].store(output[std::min(ch, channels - 1)], std::memory_order_relaxed);
    }
    meters.fast = target.speed > .5f;
    meters.hq = activeHq;
}

void AudioEngine::render(juce::AudioBuffer<float>& buffer, bool offline) noexcept
{
    const int channels = buffer.getNumChannels();
    const int totalSamples = buffer.getNumSamples();
    auto data = buffer.getArrayOfWritePointers();
    const bool hq = activeHq;
    const bool hasAkai = cpu.supportsAkai(hq, true);

    for (int offset = 0; offset < totalSamples;)
    {
        const int chunk = std::min(totalSamples - offset, maxBlockSize);
        for (int i = 0; i < chunk; ++i)
        {
            auto& f = frameRing[size_t(i)];
            f = {};
            f.hq = hq;
            f.settings = next();
            f.priming = warmup > 0;
            f.akai = familyMix.getNextValue();
            if (f.priming && --warmup == 0)
                familyMix.setTargetValue(wantAkai ? 1.f : 0.f);
            drySettled = missing && f.settings.bypass == 1.f;
            f.unavailable = drySettled;
            for (int ch = 0; ch < channels; ++ch)
            {
                const float raw = data[ch][offset + i];
                const float dry = f.dry[ch] = std::isfinite(raw) ? raw : 0.f;
                if (hq)
                    osDryBuffer.setSample(ch, i, dry);
                osInputBuffer.setSample(ch, i, dry * f.settings.input * f.settings.drive);
                input[ch] += coefficient * (std::abs(dry) - input[ch]);
            }
        }

        juce::dsp::AudioBlock<float> inputBlock(osInputBuffer.getArrayOfWritePointers(), size_t(channels),
                                                size_t(chunk));
        auto upBlock = inputBlock;
        if (hq)
        {
            juce::dsp::AudioBlock<float> dryBlock(osDryBuffer.getArrayOfWritePointers(), size_t(channels),
                                                  size_t(chunk));
            upBlock = oversampler->processSamplesUp(inputBlock);
            dryOversampler->processSamplesUp(dryBlock);
            dryOversampler->processSamplesDown(dryBlock);
        }

        bool downsample = false;
        for (int i = 0; i < chunk; ++i)
        {
            auto& f = frameRing[size_t(i)];
            if (gpu)
                gpu->begin(!offline && !missing && !f.priming && (f.akai == 0.f || f.akai == 1.f) &&
                               preferences.requestGpu.load(std::memory_order_relaxed),
                           hq, f.akai == 1.f);
            for (int ch = 0; ch < channels; ++ch)
            {
                f.dryAligned[ch] = hq ? osDryBuffer.getSample(ch, i) : f.dry[ch];
                const int count = hq ? 2 : 1;
                float samples[2]{};
                for (int sub = 0; sub < count; ++sub)
                {
                    const float x = samples[sub] =
                        std::clamp(upBlock.getSample(ch, size_t(count * i + sub)), -2.f, 2.f);
                    const auto& c = f.settings;
                    auto& neural = hq ? f.neuralHq[ch][sub] : f.neural[ch];
                    auto& correction = hq ? f.correctionHq[ch][sub] : f.correction[ch];
                    if (f.priming || f.akai < 1.f)
                    {
                        neural = hq ? cpu.processHq(ch, x, c.speed) : cpu.process(ch, x, c.speed);
                        correction = (hq ? biasHq : bias).process(ch, x, c.bias, c.speed);
                    }
                    if (hasAkai && (f.priming || f.akai > 0.f))
                    {
                        const float physical = cpu.processAkai(ch, x, c.speed, hq);
                        const float shift =
                            (hq ? akaiBiasHq : akaiBias).process(ch, physical, c.bias, c.speed);
                        if (f.akai == 1.f)
                        {
                            // Kept apart so CUDA can replace the prediction alone.
                            neural = physical;
                            correction = shift;
                        }
                        else if (f.akai > 0)
                        {
                            neural = std::lerp(neural + correction, physical + shift, f.akai);
                            correction = 0;
                        }
                    }
                }
                if (gpu)
                {
                    if (hq)
                        gpu->pushHq(ch, samples[0], samples[1]);
                    else
                        gpu->push(ch, samples[0]);
                }
            }
            if (gpu)
                f = gpu->exchange(f, channels, offline);
            downsample |= f.hq;
        }

        // PDC can return HQ frames after the input has already switched to STD.
        if (downsample)
        {
            if (!hq)
            {
                inputBlock.clear();
                upBlock = oversampler->processSamplesUp(inputBlock);
            }
            for (int i = 0; i < chunk; ++i)
            {
                const auto& f = frameRing[size_t(i)];
                for (int ch = 0; ch < channels; ++ch)
                    for (int sub = 0; sub < 2; ++sub)
                        upBlock.setSample(ch, size_t(2 * i + sub),
                                          f.neuralHq[ch][sub] + f.correctionHq[ch][sub]);
            }
            oversampler->processSamplesDown(inputBlock);
        }

        for (int i = 0; i < chunk; ++i)
        {
            const auto& f = frameRing[size_t(i)];
            const auto& c = f.settings;
            transport.advance(c.wow, c.flutter, c.speed);
            for (int ch = 0; ch < channels; ++ch)
            {
                const float prediction =
                    f.hq ? osInputBuffer.getSample(ch, i) : f.neural[ch] + f.correction[ch];
                const float wet = transport.process(ch, prediction) / c.drive + c.hiss * noise.next(ch);
                const float mixed = std::lerp(f.dryAligned[ch], wet, c.mix) * c.output;
                const float result = std::lerp(mixed, f.dry[ch], c.bypass);
                data[ch][offset + i] = std::isfinite(result) ? result : f.dry[ch];
                output[ch] += coefficient * (std::abs(data[ch][offset + i]) - output[ch]);
            }
        }
        const auto& last = frameRing[size_t(chunk - 1)];
        meters.akaiMix = last.akai;
        meters.dry = last.unavailable;
        offset += chunk;
    }
}
} // namespace nt1
