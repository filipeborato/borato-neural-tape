#pragma once
#include "Artwork.h"

namespace nt1
{
using namespace juce;
struct KnobLook final : LookAndFeel_V4
{
    SharedResourcePointer<Artwork> art;

    void drawRotarySlider(Graphics& g, int, int, int, int, float position, float, float, Slider& s) override
    {
        g.setOrigin(-s.getPosition());
        const auto key = s.getName() + "-control-";
        (*art)[key + "rotating"].draw(g, (position - 0.5f) * 270.f);
        (*art)[key + "specular-overlay"].draw(g);
    }
};

} // namespace nt1
