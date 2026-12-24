#include "PluginProcessor.h"

using namespace juce;

Tape::Tape()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", AudioChannelSet::stereo(), true)
                         .withOutput("Output", AudioChannelSet::stereo(), true)),
      state(*this, nullptr, "NT1", nt1::param::layout())
{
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

void Tape::getStateInformation(MemoryBlock& bytes)
{
    auto tree = state.copyState();
    tree.setProperty("version", 4, nullptr);
    tree.setProperty("backend", preferences.requestGpu.load() ? "gpu" : "cpu", nullptr);
    tree.setProperty("device", preferences.device.load(), nullptr);
    tree.setProperty("model", parameters.read().quality > .5f ? "nt1-chow-gru32-hq-v1" : "nt1-chow-gru16-v1", nullptr);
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
        state.replaceState(tree);
        presets.syncFromState(tree);
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Tape;
}
