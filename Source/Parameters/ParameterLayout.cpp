#include "ParameterLayout.h"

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
    if (!tree.hasType("NT1") || int(tree["version"]) > 4)
        return {};
    const int sourceVersion = int(tree["version"]);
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
    }
    tree.setProperty("version", 4, nullptr);
    return tree;
}
} // namespace nt1::param
