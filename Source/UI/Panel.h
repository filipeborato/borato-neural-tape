#pragma once
#include "Artwork.h"

namespace nt1
{
using namespace juce;
struct Panel
{
    static void draw(Graphics&, const Artwork&, float rotation, const float* meters);
};
} // namespace nt1
