#include "PluginProcessor.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>

namespace
{
using Block = juce::AudioBuffer<float>;

bool recall()
{
    Tape source, restored;
    source.preferences.requestGpu = true;
    source.preferences.device = 2;
    source.state.getParameter("bias")->setValueNotifyingHost(.875f);
    source.state.getParameter("driveDb")->setValueNotifyingHost(.75f);
    juce::MemoryBlock saved;
    source.getStateInformation(saved);
    auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), int(saved.getSize()));
    if (!xml || xml->getIntAttribute("version") != 7 ||
        xml->getStringAttribute("modelFamily") != "virtual-tape")
        return false;
    restored.setStateInformation(saved.getData(), int(saved.getSize()));
    if (!restored.preferences.requestGpu || restored.preferences.device != 2 ||
        restored.state.getRawParameterValue("bias")->load() != .875f ||
        restored.state.getRawParameterValue("driveDb")->load() != 6.f)
        return false;
    const auto v2 = nt1::param::migrate(
        juce::ValueTree::fromXml("<NT1 version=\"2\"><PARAM id=\"bias\" value=\"0.9\"/></NT1>"));
    if (float(v2.getChild(0)["value"]) != .5f || !v2.getChildWithProperty("id", "quality").isValid())
        return false;
    const auto v3 = nt1::param::migrate(
        juce::ValueTree::fromXml("<NT1 version=\"3\"><PARAM id=\"quality\" value=\"1\"/></NT1>"));
    if (float(v3.getChild(0)["value"]) != 0.f)
        return false;
    // Version 6 reversed Bias on CHOWTape only. Older sessions and presets must keep their sound.
    for (const auto* family : {"virtual-tape", "akai-4000d"})
    {
        auto old = *xml;
        const bool akai = juce::String(family) == "akai-4000d";
        old.setAttribute("version", 5);
        old.setAttribute("modelFamily", family);
        old.setAttribute("model", nt1::modelId(akai ? nt1::Family::akai : nt1::Family::chow, false));
        const auto moved = nt1::param::migrate(juce::ValueTree::fromXml(old));
        if (!moved.isValid() || int(moved["version"]) != 7 ||
            float(moved.getChildWithProperty("id", "bias")["value"]) != (akai ? .875f : .125f))
            return false;
    }
    const auto preset = nt1::PresetManager::fromXmlString(
        "<NT1Preset version=\"1\" name=\"old\"><PARAM id=\"bias\" value=\"0.25\"/></NT1Preset>");
    if (!preset || preset->values.bias != .75f)
        return false;
    // Full old Wow at 3.75 IPS was 0.355% RMS, 4.9 times the measured recorder.
    for (const auto* version : {"6", "7"})
    {
        auto tape = *xml;
        tape.setAttribute("version", version);
        for (auto* node : tape.getChildIterator())
            if (node->getStringAttribute("id") == "wow")
                node->setAttribute("value", 1);
            else if (node->getStringAttribute("id") == "tapeSpeed")
                node->setAttribute("value", 0);
        const auto moved = nt1::param::migrate(juce::ValueTree::fromXml(tape));
        const float wow = moved.getChildWithProperty("id", "wow")["value"];
        const float expected = juce::String(version) == "6" ? .848f : 1.f;
        if (std::abs(wow - expected) > .002f ||
            float(moved.getChildWithProperty("id", "flutter")["value"]) != 0.f)
            return false;
    }
    if (restored.preferences.transportSeed != source.preferences.transportSeed)
        return false;
    std::array<uint32_t, 32> seeds;
    for (auto& seed : seeds)
        seed = Tape{}.preferences.transportSeed;
    std::sort(seeds.begin(), seeds.end());
    if (seeds.front() == 0 || std::adjacent_find(seeds.begin(), seeds.end()) != seeds.end())
    {
        std::cout << "instances share a transport seed: " << seeds.front() << '\n';
        return false;
    }
    struct Listener final : juce::AudioProcessorListener
    {
        bool dirty = false;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& changes) override
        {
            dirty |= changes.nonParameterStateChanged;
        }
    } listener;
    source.addListener(&listener);
    source.selectFamily(nt1::Family::akai);
    source.removeListener(&listener);
    if (!listener.dirty)
        return false;
    source.state.getParameter(nt1::param::quality)->setValueNotifyingHost(1.f);
    source.getStateInformation(saved);
    restored.setStateInformation(saved.getData(), int(saved.getSize()));
    if (restored.state.getRawParameterValue(nt1::param::quality)->load() != 1.f ||
        restored.preferences.family != nt1::Family::akai)
        return false;
    auto invalid = [&](const char* key, const char* value)
    {
        auto copy = *xml;
        copy.setAttribute(key, value);
        juce::AudioProcessor::copyXmlToBinary(copy, saved);
        restored.setStateInformation(saved.getData(), int(saved.getSize()));
        return restored.preferences.family == nt1::Family::akai &&
               restored.state.getRawParameterValue("quality")->load() == 1.f;
    };
    if (!invalid("version", "8") || !invalid("version", "bad") || !invalid("modelFamily", "other") ||
        !invalid("model", "nt1-akai-gru16-v1") || !invalid("device", "-1"))
        return false;
    xml->setAttribute("version", 4);
    xml->removeAttribute("modelFamily");
    juce::AudioProcessor::copyXmlToBinary(*xml, saved);
    restored.setStateInformation(saved.getData(), int(saved.getSize()));
    if (restored.preferences.family != nt1::Family::chow)
        return false;
    auto old = juce::ValueTree::fromXml(
        "<NT1><PARAM id=\"drive\" value=\"75\"/><PARAM id=\"power\" value=\"0\"/></NT1>");
    const auto migrated = nt1::param::migrate(old);
    return migrated.getChild(0)["id"].toString() == "driveDb" &&
           std::abs(float(migrated.getChild(0)["value"]) - 6.f) < .001f &&
           migrated.getChild(1)["id"].toString() == "bypass" && float(migrated.getChild(1)["value"]) == 1.f;
}

// Full depth must stay inside the delay line, and knob moves must not click.
bool transportMotion()
{
    for (int rate : {44100, 48000, 96000})
    {
        const float samplesPerMs = float(rate) / 1000;
        nt1::TapeTransport tape;
        tape.prepare(rate, 77);
        float previous = 0, largest = 0, low = 1e9f, high = 0;
        for (int i = 0; i < rate * 600; ++i)
        {
            tape.advance(1, 1, 1, i / (rate * 60) % 2 ? 1.f : 0.f);
            low = std::min(low, tape.getDelay());
            high = std::max(high, tape.getDelay());
        }
        if (low < 16 || high > 8 * samplesPerMs || high - low < 2 * samplesPerMs)
            return false;
        tape.prepare(rate, 77);
        for (int i = 0; i < rate * 4; ++i)
        {
            const float knob = i / (rate / 2) % 2 ? 1.f : 0.f;
            const float x = std::sin(float(i % rate) / float(rate) * 200 * juce::MathConstants<float>::twoPi);
            tape.advance(knob, knob, 1, 1);
            const float y = tape.process(0, x);
            if (i < rate / 2 && y != x)
                return false;
            largest = std::max(largest, std::abs(y - previous));
            previous = y;
        }
        const float slope = 200 * juce::MathConstants<float>::twoPi / float(rate);
        std::cout << "transport " << rate << " delay ms " << low / samplesPerMs << " to "
                  << high / samplesPerMs << ", largest step " << largest / slope << " of the tone\n";
        if (largest > 2.5f * slope)
            return false;
    }
    return true;
}

bool presetSystem()
{
    const auto& factory = nt1::PresetManager::factoryPresets();
    if (factory.size() != 10)
        return false;
    const char* expectedNames[]{"Studio Master",   "Analog Glue",      "Warm Reel",  "Driven Tape",
                                "Vintage Console", "Worn Tape",        "Dream Reel", "Lo-Fi Archive",
                                "Parallel Tape",   "Neutral Reference"};
    for (size_t i = 0; i < factory.size(); ++i)
    {
        if (factory[i].name != expectedNames[i] || !factory[i].factory)
            return false;
        const auto xml = nt1::PresetManager::toXmlString(factory[i]);
        if (xml.contains("backend") || xml.contains("device") || xml.contains("requestGpu") ||
            xml.contains("quality") || xml.contains("bypass"))
            return false;
        auto parsed = nt1::PresetManager::fromXmlString(xml);
        if (!parsed || parsed->name != factory[i].name)
            return false;
    }
    if (nt1::PresetManager::fromXmlString("<NT1 version=\"3\"/>").has_value() ||
        nt1::PresetManager::fromXmlString("<NT1Preset version=\"99\" name=\"bad\"/>").has_value())
        return false;

    const auto tempDir =
        juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("nt1-preset-test");
    tempDir.deleteRecursively();

    Tape a;
    a.selectFamily(nt1::Family::akai);
    a.preferences.requestGpu = true;
    a.preferences.device = 1;
    a.state.getParameter(nt1::param::bypass)->setValueNotifyingHost(1.f);
    nt1::PresetManager mgrA(a.state, tempDir);
    if (mgrA.count() != 10 || mgrA.displayLabel() != "Default")
        return false;
    if (!mgrA.applyPresetByName("Warm Reel"))
        return false;
    // Applying a sound preset must preserve hardware preferences and bypass.
    if (a.preferences.family != nt1::Family::akai || !a.preferences.requestGpu || a.preferences.device != 1 ||
        a.state.getRawParameterValue(nt1::param::bypass)->load() < .5f || mgrA.isModified() ||
        mgrA.displayLabel() != "Warm Reel")
        return false;

    a.state.getParameter("driveDb")->setValueNotifyingHost(.9f);
    if (!mgrA.isModified() || mgrA.displayLabel() != "Warm Reel *")
        return false;
    if (mgrA.saveUserPreset("Studio Master")) // Must not overwrite a factory preset
        return false;
    if (!mgrA.saveUserPreset("Test User Tape") || mgrA.count() != 11 || mgrA.isModified() ||
        mgrA.displayLabel() != "Test User Tape")
        return false;

    // Reload user preset from disk in a second manager and verify no hardware state leak
    Tape b;
    nt1::PresetManager mgrB(b.state, tempDir);
    if (mgrB.count() != 11 || !mgrB.applyPresetByName("Test User Tape") || b.preferences.requestGpu ||
        b.preferences.device != 0)
        return false;
    if (!mgrB.deleteUserPreset(10) || mgrB.count() != 10)
        return false;
    tempDir.deleteRecursively();

    // APVTS host state roundtrip with preset name + modified flag + backward compatibility
    Tape hostSrc, hostDst;
    hostSrc.presets.applyPresetByName("Driven Tape");
    hostSrc.state.getParameter("mix")->setValueNotifyingHost(.75f);
    juce::MemoryBlock stateBytes;
    hostSrc.getStateInformation(stateBytes);
    hostDst.setStateInformation(stateBytes.getData(), int(stateBytes.getSize()));
    if (hostDst.presets.currentName() != "Driven Tape" || !hostDst.presets.isModified() ||
        std::abs(hostDst.state.getRawParameterValue("mix")->load() - .75f) > 1e-4f)
        return false;

    // Switching continuously across all 10 presets at 44.1 / 48 / 96 kHz without clicks or NaNs
    for (int rate : {44100, 48000, 96000})
    {
        Tape switcher;
        juce::MidiBuffer midi;
        switcher.prepareToPlay(rate, 256);
        Block buf(2, 256);
        float prevSample = 0.f;
        float maxStep = 0.f;
        for (int p = 0; p < 10; ++p)
        {
            switcher.presets.applyPreset(p);
            for (int blk = 0; blk < 12; ++blk)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float s = .25f * std::sin(2.f * juce::MathConstants<float>::pi * 220.f *
                                                    float((p * 12 + blk) * 256 + i) / float(rate));
                    buf.setSample(0, i, s);
                    buf.setSample(1, i, s);
                }
                switcher.processBlock(buf, midi);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 256; ++i)
                    {
                        const float v = buf.getSample(ch, i);
                        if (!std::isfinite(v))
                            return false;
                        if (ch == 0 && (p > 0 || blk > 1))
                            maxStep = std::max(maxStep, std::abs(v - prevSample));
                        if (ch == 0)
                            prevSample = v;
                    }
            }
        }
        if (maxStep > 0.25f)
            return false;
    }
    return true;
}

bool invariant(int rate, bool hq = false)
{
    Tape tape;
    juce::MidiBuffer midi;
    tape.state.getParameter("mix")->setValueNotifyingHost(1.f);
    tape.state.getParameter("bias")->setValueNotifyingHost(.125f);
    tape.state.getParameter(nt1::param::quality)->setValueNotifyingHost(hq ? 1.f : 0.f);
    tape.prepareToPlay(rate, 64);
    Block a(2, 4097);
    a.clear();
    for (int i = 0; i < 4097; ++i)
        a.setSample(0, i, .3f * std::sin(i * .23f));
    a.setSample(0, 0, .5f);
    Block b(a);
    tape.processBlock(a, midi);
    const int delay = tape.meters.gpuCompiled ? nt1::GpuPipeline::delay(64) : 0;
    if (tape.getLatencySamples() != delay || (!hq && std::abs(a.getSample(0, delay)) < .01f) ||
        (hq && a.getMagnitude(0, delay, 32) < .01f) || a.getMagnitude(1, 0, 4097) > 1e-5f)
        return false;
    tape.reset();
    for (int offset = 0; offset < 4097;)
    {
        const int n = std::min(4097 - offset, (offset * 13) % 317 + 1);
        Block slice(b.getArrayOfWritePointers(), 2, offset, n);
        tape.processBlock(slice, midi);
        offset += n;
    }
    for (int i = 0; i < 4097; ++i)
        if (std::abs(a.getSample(0, i) - b.getSample(0, i)) > (hq ? 1e-5f : 0.f))
            return false;
    b.setSample(0, 1, std::numeric_limits<float>::quiet_NaN());
    b.setSample(1, 0, std::numeric_limits<float>::infinity());
    tape.processBlock(b, midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 4097; ++i)
            if (!std::isfinite(b.getSample(ch, i)))
                return false;
    return true;
}

bool familySwitch(int rate, bool hq)
{
    Tape a, b;
    juce::MidiBuffer midi;
    for (auto* t : {&a, &b})
    {
        t->state.getParameter("mix")->setValueNotifyingHost(1);
        t->state.getParameter("quality")->setValueNotifyingHost(hq ? 1.f : 0.f);
        t->prepareToPlay(rate, 256);
    }
    b.selectFamily(nt1::Family::akai);
    const int delay = a.getLatencySamples();
    Block ref(2, 4096);
    ref.clear();
    for (int i = 0; i < 4096; ++i)
        ref.setSample(0, i, .12f * std::sin(i * .15f));
    Block actual(ref);
    a.processBlock(ref, midi);
    b.processBlock(actual, midi);
    if (b.meters.akaiMix != 1.f || a.meters.akaiMix != 0.f || actual.getMagnitude(1, 0, 4096) > 1e-5f)
        return false;
    float diff = 0;
    for (int i = delay; i < 4096; ++i)
        diff = std::max(diff, std::abs(ref.getSample(0, i) - actual.getSample(0, i)));
    if (diff < .001f || actual.getMagnitude(0, delay, 2048) < .01f)
        return false;
    int pos = 4096;
    float last = ref.getSample(0, 4095);
    for (int n = 0; n < 30; ++n)
    {
        const int sizes[]{32, 127, 256, 513, 1024};
        Block block(2, sizes[n % 5]);
        block.clear();
        for (int i = 0; i < block.getNumSamples(); ++i)
            block.setSample(0, i, .12f * std::sin(pos++ * .15f));
        a.selectFamily(n < 16 && n % 3 == 2 ? nt1::Family::chow : nt1::Family::akai);
        a.processBlock(block, midi);
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const float y = block.getSample(0, i);
            if (!std::isfinite(y) || std::abs(y - last) > .08f)
                return false;
            last = y;
        }
    }
    if (a.meters.akaiMix != 1.f || a.getLatencySamples() != delay)
        return false;
    // IPS changes crossfade between the two Akai tapes. They never click.
    for (int n = 0; n < 24; ++n)
    {
        a.state.getParameter(nt1::param::speed)->setValueNotifyingHost(n / 4 % 2 ? 1.f : 0.f);
        Block block(2, 512);
        block.clear();
        for (int i = 0; i < 512; ++i)
            block.setSample(0, i, .12f * std::sin(pos++ * .15f));
        a.processBlock(block, midi);
        for (int i = 0; i < 512; ++i)
        {
            const float y = block.getSample(0, i);
            if (!std::isfinite(y) || std::abs(y - last) > .08f)
                return false;
            last = y;
        }
        if (a.meters.akaiMix != 1.f)
            return false;
    }

    // Without a pack for the host rate, Akai passes exact dry audio and keeps the saved family.
    Tape missing;
    missing.selectFamily(nt1::Family::akai);
    missing.state.getParameter("mix")->setValueNotifyingHost(1);
    missing.prepareToPlay(22050, 256);
    ref.clear();
    missing.processBlock(ref, midi);
    const int offset = missing.getLatencySamples();
    ref.clear();
    ref.setSample(0, 0, .25f);
    missing.processBlock(ref, midi);
    return missing.meters.effective == nt1::Backend::unavailable && ref.getSample(0, offset) == .25f &&
           missing.preferences.family == nt1::Family::akai;
}

void measure(std::ostream& out, int rate, int frames, int channels, int instances, int mode = -1)
{
    auto tape = std::make_unique<Tape[]>(instances);
    juce::MidiBuffer midi;
    Block buffer(channels, frames);
    for (int j = 0; j < instances; ++j)
        tape[j].prepareToPlay(rate, frames);
    std::array<double, 100> times{};
    for (int i = -10; i < int(times.size()); ++i)
    {
        for (int ch = 0; ch < channels; ++ch)
            for (int k = 0; k < frames; ++k)
                buffer.setSample(ch, k, .2f * std::sin(.1f * (i * frames + k)));
        if (mode >= 0)
            for (int j = 0; j < instances; ++j)
                tape[j].preferences.family =
                    (mode == 1 || (mode == 2 && (i / 5) % 2 == 0)) ? nt1::Family::akai : nt1::Family::chow;
        auto start = std::chrono::steady_clock::now();
        for (int j = 0; j < instances; ++j)
            tape[j].processBlock(buffer, midi);
        auto elapsed = std::chrono::steady_clock::now() - start;
        if (i >= 0)
            times[i] = std::chrono::duration<double, std::micro>(elapsed).count();
    }
    std::sort(times.begin(), times.end());
    const double limit = frames * 1e6 / rate;
    const double mean = std::accumulate(times.begin(), times.end(), 0.) / times.size();
    out << rate << ',' << frames << ',' << channels << ',' << instances << ',' << limit << ',' << mean << ','
        << times[94] << ',' << times[98] << ',' << times.back() << ',' << 100 * mean / limit << ','
        << std::count_if(times.begin(), times.end(), [limit](double x) { return x > limit; }) << ','
        << tape[0].getLatencySamples();
    if (mode >= 0)
        out << ',' << times[49] << ','
            << (mode == 0   ? "chow"
                : mode == 1 ? "akai"
                            : "switch")
            << ',' << instances * sizeof(Tape);
    out << '\n';
}
} // namespace

bool checkProcessing()
{
    if (!recall() || !transportMotion() || !presetSystem())
        return false;
    std::ofstream out("validation/cpu.csv");
    out << "rate,frames,channels,instances,deadline_us,mean_us,p95_us,p99_us,worst_us,wall_percent,misses,"
           "pdc\n";
    for (int rate : {44100, 48000, 96000})
    {
        if (!invariant(rate, false) || !invariant(rate, true) || !familySwitch(rate, false) ||
            !familySwitch(rate, true))
            return false;
        for (int frames : {64, 128, 256, 512, 1024})
            for (int channels : {1, 2})
                for (int instances : {1, 2})
                    measure(out, rate, frames, channels, instances);
    }
    if (!Tape{}.meters.gpuCompiled)
    {
        std::ofstream bench("validation/family-cpu.csv");
        bench << "rate,frames,channels,instances,deadline_us,mean_us,p95_us,p99_us,worst_us,wall_percent,"
                 "misses,pdc,p50_us,mode,object_bytes_excluding_heap\n";
        for (int instances : {1, 4, 8, 16, 32})
            for (int mode : {0, 1, 2})
                measure(bench, 48000, 256, 2, instances, mode);
        if (!bench)
            return false;
    }
    return bool(out);
}
