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
    meters.underruns = meters.gpuJobs = 0;
    rate = sampleRate;
    maxBlockSize = std::max(1, maximumBlock);
    cpu.prepare(rate);
    meters.rate = rate;
#ifdef NT1_CUDA
    if (cpu.getCapabilities().validRate)
        gpu = std::make_unique<GpuPipeline>(cpu, meters, preferences, rate, maxBlockSize);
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
    TapeTransport::warmUp();

    activeHq = initial.quality > .5f && cpu.getCapabilities().hq;
    meters.latency = gpu ? gpu->latency : cpu.getLatencySamples();
    meters.effective = cpu.getStatus();
    meters.fast = initial.speed > .5f;
    meters.hq = activeHq;
    coefficient = rate > 0 ? float(1 - std::exp(-10. / rate)) : 1.f;
    familyMix.reset(std::max(1, rate), .02);
    select(true);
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
    transport.prepare(rate, preferences.transportSeed.load(std::memory_order_relaxed));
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

void AudioEngine::select(bool initialise) noexcept
{
    const bool akai = preferences.family == Family::akai;
    const float target = akai ? 1.f : 0.f;
    if (initialise)
    {
        warmup = 0;
        familyMix.setCurrentAndTargetValue(target);
        meters.akaiMix = target;
    }
    else if (akai != wantAkai)
    {
        // Prime only the incoming family on live input. Reversals keep both histories.
        warmup = !familyMix.isSmoothing() && familyMix.getCurrentValue() != target ? 256 : 0;
        if (!warmup)
            familyMix.setTargetValue(target);
    }
    wantAkai = akai;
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
    select(firstBlock);
    update(target, firstBlock);
    firstBlock = false;
    // A restored project brings its own motion.
    if (const auto seed = preferences.transportSeed.load(std::memory_order_relaxed);
        seed != transport.getSeed())
        transport.prepare(rate, seed);
    render(buffer, offline);

    for (int ch = 0; ch < 2; ++ch)
    {
        meters.input[ch].store(input[std::min(ch, channels - 1)], std::memory_order_relaxed);
        meters.output[ch].store(output[std::min(ch, channels - 1)], std::memory_order_relaxed);
    }
    meters.fast = target.speed > .5f;
    meters.hq = activeHq;
}

// Turns the model input of a frame into the tape signal. CUDA may already have stored the prediction in y.
void AudioEngine::predict(Frame& f, int channels) noexcept
{
    const auto& c = f.settings;
    for (int ch = 0; ch < channels; ++ch)
        for (int sub = 0; sub < (f.hq ? 2 : 1); ++sub)
        {
            const float x = f.x[ch][sub];
            float& y = f.y[ch][sub];
            const float gpuPrediction = y;
            if (f.priming || f.akai < 1.f)
            {
                y = f.predicted ? gpuPrediction
                    : f.hq      ? cpu.processHq(ch, x, c.speed)
                                : cpu.process(ch, x, c.speed);
                y += (f.hq ? biasHq : bias).process(ch, x, c.bias, c.speed);
            }
            if (f.priming || f.akai > 0.f)
            {
                float akai = f.predicted ? gpuPrediction : cpu.processAkai(ch, x, c.speed, f.hq);
                akai += (f.hq ? akaiBiasHq : akaiBias).process(ch, akai, c.bias, c.speed);
                if (f.akai > 0.f)
                    y = f.akai == 1.f ? akai : std::lerp(y, akai, f.akai);
            }
        }
}

void AudioEngine::render(juce::AudioBuffer<float>& buffer, bool offline) noexcept
{
    const int channels = buffer.getNumChannels();
    const int totalSamples = buffer.getNumSamples();
    auto data = buffer.getArrayOfWritePointers();
    const bool hq = activeHq;

    for (int offset = 0; offset < totalSamples;)
    {
        const int chunk = std::min(totalSamples - offset, maxBlockSize);
        for (int i = 0; i < chunk; ++i)
        {
            auto& f = frameRing[size_t(i)];
            f = {};
            f.live = true;
            f.hq = hq;
            f.settings = next();
            f.priming = warmup > 0;
            f.akai = familyMix.getNextValue();
            if (f.priming && --warmup == 0)
                familyMix.setTargetValue(wantAkai ? 1.f : 0.f);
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
            for (int ch = 0; ch < channels; ++ch)
            {
                f.dryAligned[ch] = hq ? osDryBuffer.getSample(ch, i) : f.dry[ch];
                const int count = hq ? 2 : 1;
                for (int sub = 0; sub < count; ++sub)
                    f.x[ch][sub] = std::clamp(upBlock.getSample(ch, size_t(count * i + sub)), -2.f, 2.f);
            }
            if (gpu)
                f = gpu->exchange(f, channels,
                                  !offline && preferences.requestGpu.load(std::memory_order_relaxed));
            if (f.live)
                predict(f, channels);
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
                        upBlock.setSample(ch, size_t(2 * i + sub), f.y[ch][sub]);
            }
            oversampler->processSamplesDown(inputBlock);
        }

        for (int i = 0; i < chunk; ++i)
        {
            const auto& f = frameRing[size_t(i)];
            const auto& c = f.settings;
            transport.advance(c.wow, c.flutter, c.mix, c.speed);
            for (int ch = 0; ch < channels; ++ch)
            {
                const float prediction = f.hq ? osInputBuffer.getSample(ch, i) : f.y[ch][0];
                const float wet = prediction / c.drive + c.hiss * noise.next(ch);
                // Dry and wet share the tape motion. Moving only one of them makes a comb filter.
                const float mixed = transport.process(ch, std::lerp(f.dryAligned[ch], wet, c.mix)) * c.output;
                const float result = std::lerp(mixed, f.dry[ch], c.bypass);
                data[ch][offset + i] = std::isfinite(result) ? result : f.dry[ch];
                output[ch] += coefficient * (std::abs(data[ch][offset + i]) - output[ch]);
            }
        }
        meters.akaiMix = frameRing[size_t(chunk - 1)].akai;
        offset += chunk;
    }
}
} // namespace nt1
