#pragma once
#include "Artwork.h"

namespace nt1
{
using namespace juce;
struct Key final : Button
{
    Key(const Artwork& a, String id)
        : Button(id), art(a), prefix(id + "-"), hit(rect(a.layout["hit"][Identifier(id)]))
    {
        setBounds(a[prefix + "active"].bounds.getUnion(a[prefix + "inactive"].bounds).getUnion(hit));
    }

    bool hitTest(int x, int y) override { return hit.contains(getPosition() + Point<int>(x, y)); }

    void paintButton(Graphics& g, bool, bool down) override
    {
        g.setOrigin(-getPosition());
        art[prefix + (!isEnabled()       ? "disabled"
                      : down             ? "pressed"
                      : getToggleState() ? "active"
                                         : "inactive")]
            .draw(g);
    }

    const Artwork& art;
    String prefix;
    Rectangle<int> hit;
};

} // namespace nt1
