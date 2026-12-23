#pragma once
#include "Artwork.h"

namespace nt1
{
using namespace juce;
struct Display final : Component
{
    explicit Display(const Artwork& a) : art(a) { setBounds(1312, 143, 244, 48); }

    void paint(Graphics& g) override
    {
        g.setOrigin(-getPosition());
        const auto& text = readout.isEmpty() ? status : readout;
        if (powered && text.isEmpty())
            art["model"].draw(g);
        else if (powered)
        {
            static constexpr int digits[][5]{
                {62, 81, 73, 69, 62},  {0, 66, 127, 64, 0},  {66, 97, 81, 73, 70}, {33, 65, 69, 75, 49},
                {24, 20, 18, 127, 16}, {39, 69, 69, 69, 57}, {60, 74, 73, 73, 48}, {1, 113, 9, 5, 3},
                {54, 73, 73, 73, 54},  {6, 73, 73, 41, 30},  {8, 8, 8, 8, 8},      {0, 96, 96, 0, 0},
                {62, 65, 65, 65, 34},  {127, 9, 9, 9, 6},    {63, 64, 64, 64, 63}};
            const String alphabet("0123456789-.CPU");
            const auto& led = art.layout["led"];
            const float dx = float(led[2]), dy = float(led[3]);
            const float left = getBounds().getCentreX() - (text.length() * 6 - 2) * dx * 0.5f;
            for (int i = 0; i < text.length(); ++i)
            {
                const int digit = alphabet.indexOfChar(text[i]);
                if (digit < 0)
                    continue;
                for (int x = 0; x < 5; ++x)
                    for (int y = 0; y < 7; ++y)
                        if (digits[digit][x] & (1 << y))
                        {
                            const Point<float> p{left + (6 * i + x) * dx, float(led[1]) + y * dy};
                            g.setGradientFill(ColourGradient(Colour(0xb0ff8400), p, Colours::transparentBlack,
                                                             p.translated(5, 0), true));
                            g.fillEllipse(p.x - 5, p.y - 5, 10, 10);
                            g.setColour(Colour(0xffffb429));
                            g.fillEllipse(p.x - 1.34f, p.y - 1.34f, 2.68f, 2.68f);
                            g.setColour(Colour(0xfffff2ad));
                            g.fillEllipse(p.x - .72f, p.y - .72f, 1.44f, 1.44f);
                        }
            }
        }
        art["glass"].draw(g);
    }

    const Artwork& art;
    bool powered = true;
    String readout, status;
};

} // namespace nt1
