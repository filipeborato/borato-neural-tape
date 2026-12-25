#include "PluginProcessor.h"

using namespace juce;

Tape::Tape()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", AudioChannelSet::stereo(), true)
                         .withOutput("Output", AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "NT1", nt1::param::layout())
{
    preferences.transportSeed = uint32(2 + Random().nextInt(0x7ffffff0));
}

bool Tape::isBusesLayoutSupported(const BusesLayout& layout) const
{
    const auto channels = layout.getMainOutputChannelSet();
    return channels == layout.getMainInputChannelSet() &&
           (channels == AudioChannelSet::mono() || channels == AudioChannelSet::stereo());
}

void Tape::prepareToPlay(double sr, int maximumBlock)
{
    engine.prepare(sr == std::round(sr) ? int(sr) : 0, maximumBlock, parameters.read());
    setLatencySamples(meters.latency.load());
}

void Tape::processBlock(AudioBuffer<float>& buffer, MidiBuffer&)
{
    engine.process(buffer, parameters.read(), isNonRealtime());
}

void Tape::processBlockBypassed(AudioBuffer<float>& buffer, MidiBuffer&)
{
    auto settings = parameters.read();
    settings.bypass = 1.f;
    engine.process(buffer, settings, isNonRealtime());
}

void Tape::selectFamily(nt1::Family family)
{
    if (preferences.family.exchange(family) != family)
        updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true));
}

void Tape::getStateInformation(MemoryBlock& bytes)
{
    auto tree = state.copyState();
    const auto family = preferences.family.load();
    const bool hq = float(tree.getChildWithProperty("id", nt1::param::quality)["value"]) > .5f;
    tree.setProperty("version", 7, nullptr);
    tree.setProperty("transportSeed", String(preferences.transportSeed.load()), nullptr);
    tree.setProperty("modelFamily", nt1::familyId(family), nullptr);
    tree.setProperty("backend", preferences.requestGpu.load() ? "gpu" : "cpu", nullptr);
    tree.setProperty("device", preferences.device.load(), nullptr);
    tree.setProperty("model", nt1::modelId(family, hq), nullptr);
    presets.writeToState(tree);
    if (auto xml = tree.createXml())
        copyXmlToBinary(*xml, bytes);
}

void Tape::setStateInformation(const void* bytes, int size)
{
    if (auto xml = getXmlFromBinary(bytes, size))
    {
        auto tree = nt1::param::migrate(ValueTree::fromXml(*xml));
        if (!tree.isValid())
            return;
        preferences.device = jlimit(0, 999, int(tree["device"]));
        preferences.requestGpu = tree["backend"].toString() == "gpu";
        // Sessions older than version 7 have no seed and keep the one of this instance. Preview builds gave
        // half of the instances seed 1, so those also get their own.
        if (const auto seed = uint32(tree["transportSeed"].toString().getLargeIntValue()); seed > 1)
            preferences.transportSeed = seed;
        state.replaceState(tree);
        preferences.family = tree["modelFamily"].toString() == nt1::familyId(nt1::Family::akai)
                                 ? nt1::Family::akai
                                 : nt1::Family::chow;
        presets.syncFromState(tree);
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Tape;
}
