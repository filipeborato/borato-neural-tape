#pragma once
#include "Artwork.h"

namespace nt1
{
using namespace juce;
struct Display final : Button
{
    explicit Display(const Artwork& a) : Button("MODEL"), art(a)
    {
        setComponentID("model");
        setBounds(1312, 143, 244, 48);
        setWantsKeyboardFocus(true);
    }

    void paintButton(Graphics& g, bool over, bool down) override
    {
        g.setOrigin(-getPosition());
        const bool showModel = readout.isEmpty() && status.isEmpty();
        const auto& text = showModel ? model : (readout.isEmpty() ? status : readout);
        if (over || down || hasKeyboardFocus(true))
        {
            g.setColour(Colour(0xffffb429));
            g.drawRoundedRectangle(getBounds().toFloat().reduced(2), 5.f, 2.f);
        }
        if (powered || showModel)
        {
            if (!powered)
                g.beginTransparencyLayer(.55f);
            static constexpr int digits[][5]{
                {62, 81, 73, 69, 62},  {0, 66, 127, 64, 0},  {66, 97, 81, 73, 70}, {33, 65, 69, 75, 49},
                {24, 20, 18, 127, 16}, {39, 69, 69, 69, 57}, {60, 74, 73, 73, 48}, {1, 113, 9, 5, 3},
                {54, 73, 73, 73, 54},  {6, 73, 73, 41, 30},  {8, 8, 8, 8, 8},      {0, 96, 96, 0, 0},
                {62, 65, 65, 65, 34},  {127, 9, 9, 9, 6},    {63, 64, 64, 64, 63}, {127, 8, 8, 8, 127},
                {62, 65, 65, 65, 62},  {63, 64, 56, 64, 63}, {1, 1, 127, 1, 1},    {126, 9, 9, 9, 126},
                {127, 73, 73, 73, 65}, {127, 8, 20, 34, 65}, {0, 65, 127, 65, 0},  {127, 65, 65, 34, 28},
                {127, 9, 25, 41, 70},  {3, 4, 120, 4, 3}};
            const String alphabet("0123456789-.CPUHOWTAEKIDRY");
            const auto& led = art.layout["led"];
            const float dx = std::min(float(led[2]), 210.f / (text.length() * 6)), dy = float(led[3]);
            const float left =
                getBounds().getCentreX() - (showModel ? 8.f : 0.f) - (text.length() * 6 - 2) * dx * 0.5f;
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
            if (showModel)
            {
                const float x = float(getRight() - 17), y = float(getBounds().getCentreY());
                g.setColour(Colour(0xffffb429));
                g.drawLine(x - 6, y - 3, x, y + 3, 2.5f);
                g.drawLine(x, y + 3, x + 6, y - 3, 2.5f);
            }
            if (!powered)
                g.endTransparencyLayer();
        }
        art["glass"].draw(g);
    }

    const Artwork& art;
    bool powered = true;
    String readout, status, model{"CHOWTAPE"};
};

} // namespace nt1
