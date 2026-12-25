#include "ParameterLayout.h"
#include "../DSP/TapeTransport.h"
#include "../Neural/ModelFamily.h"
#include <charconv>

namespace nt1::param
{
using namespace juce;

State::ParameterLayout layout()
{
    State::ParameterLayout params;
    for (auto k : knobs)
    {
        auto attributes = AudioParameterFloatAttributes().withLabel(k.minimum < 0 ? "dB" : "");
        params.add(std::make_unique<AudioParameterFloat>(ParameterID{k.id, 2}, String(k.layer).toUpperCase(),
                                                         NormalisableRange<float>(k.minimum, k.maximum),
                                                         k.initial, attributes));
    }
    params.add(
        std::make_unique<AudioParameterChoice>(ParameterID{speed, 2}, "Tape Speed",
                                               StringArray{"3.75 IPS", "7.5 IPS"}, 1),
        std::make_unique<AudioParameterChoice>(ParameterID{quality, 2}, "Quality", StringArray{"STD", "HQ"},
                                               0, AudioParameterChoiceAttributes().withAutomatable(false)),
        std::make_unique<AudioParameterBool>(ParameterID{bypass, 2}, "Bypass", false));
    return params;
}

ValueTree migrate(ValueTree tree)
{
    const int sourceVersion = int(tree["version"]);
    if (!tree.hasType("NT1") || sourceVersion < 0 || sourceVersion > 7 ||
        (tree.hasProperty("version") && tree["version"].toString() != String(sourceVersion)))
        return {};
    auto family = Family::chow;
    if (sourceVersion >= 5)
    {
        if (tree["modelFamily"].toString() == familyId(Family::akai))
            family = Family::akai;
        const auto backend = tree["backend"].toString();
        const int device = int(tree["device"]);
        if (tree["modelFamily"].toString() != familyId(family) || (backend != "cpu" && backend != "gpu") ||
            device < 0 || device > 999 || tree["device"].toString() != String(device) ||
            tree.getNumChildren() != int(std::size(knobs)) + 3)
            return {};
    }
    StringArray seen;
    for (const auto& node : tree)
    {
        const String id = node["id"];
        const auto text = node["value"].toString().toStdString();
        float value = 0;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        if (!node.hasType("PARAM") || id.isEmpty() || seen.contains(id) || parsed.ptr != end ||
            parsed.ec != std::errc{} || !std::isfinite(value))
            return {};
        seen.add(id);
        if (sourceVersion >= 5)
        {
            bool valid = (id == speed || id == quality || id == bypass) && (value == 0 || value == 1);
            for (auto k : knobs)
                if (id == k.id)
                    valid = value >= k.minimum && value <= k.maximum;
            if (!valid)
                return {};
        }
    }
    if (sourceVersion < 2)
    {
        for (auto node : tree)
        {
            const String id = node["id"];
            float value = node["value"];
            if (id == "power")
            {
                node.setProperty("id", bypass, nullptr);
                value = 1 - value;
            }
            else if (id == "speed")
                node.setProperty("id", speed, nullptr);
            else if (id == "hq")
                node.setProperty("id", quality, nullptr);
            for (auto k : knobs)
                if (id == k.layer)
                {
                    node.setProperty("id", k.id, nullptr);
                    if (id == "drive")
                        value = .24f * value - 12;
                    else if (k.minimum == 0)
                        value *= .01f;
                }
            node.setProperty("value", value, nullptr);
        }
    }
    for (auto node : tree)
    {
        if (!std::isfinite(float(node["value"])))
            return {};
        if (sourceVersion < 4 && node["id"].toString() == quality)
            node.setProperty("value", 0.f, nullptr);
        if (sourceVersion < 3 && node["id"].toString() == "bias")
            node.setProperty("value", .5f, nullptr);
        // Version 6 reversed the CHOWTape Bias knob. Akai kept its direction.
        if (sourceVersion < 6 && family == Family::chow && node["id"].toString() == "bias")
            node.setProperty("value", 1 - float(node["value"]), nullptr);
    }
    // Version 7 replaced the two sines behind Wow and Flutter. Keep the amount of speed error.
    if (sourceVersion < 7)
    {
        const auto tape = tree.getChildWithProperty("id", speed);
        const bool fast = !tape.isValid() || float(tape["value"]) > .5f;
        for (auto id : {"wow", "flutter"})
            if (auto node = tree.getChildWithProperty("id", id); node.isValid())
                node.setProperty("value",
                                 convertTransportKnob(float(node["value"]), String(id) == "flutter", fast),
                                 nullptr);
    }
    auto addMissing = [&](const char* id, float value)
    {
        if (!tree.getChildWithProperty("id", id).isValid())
            tree.appendChild(ValueTree("PARAM", {{"id", id}, {"value", value}}), nullptr);
    };
    if (sourceVersion < 4)
        addMissing(quality, 0.f);
    if (sourceVersion < 3)
        addMissing("bias", .5f);
    const bool hq = float(tree.getChildWithProperty("id", quality)["value"]) > .5f;
    if (sourceVersion >= 5 && tree["model"].toString() != modelId(family, hq))
        return {};
    tree.setProperty("version", 7, nullptr);
    tree.setProperty("modelFamily", familyId(family), nullptr);
    tree.setProperty("model", modelId(family, hq), nullptr);
    return tree;
}
} // namespace nt1::param
