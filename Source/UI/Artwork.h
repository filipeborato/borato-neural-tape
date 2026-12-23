#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

namespace nt1
{
using namespace juce;
Rectangle<int> rect(const var&);

struct Layer
{
    Image images[2];
    Rectangle<int> bounds;
    Point<float> pivot;
    float angle;

    void draw(Graphics&, float delta = 0) const;
};

struct Artwork
{
    var layout;
    std::map<String, Layer> layers;

    Artwork();

    const Layer& operator[](const String& key) const { return layers.at(key); }

    float meterAngle(float level) const;
};

} // namespace nt1
