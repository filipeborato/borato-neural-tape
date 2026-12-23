#include "Artwork.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <BinaryData.h>

namespace nt1
{
Rectangle<int> rect(const var& a)
{
    return {roundToInt(double(a[0])), roundToInt(double(a[1])), int(a[2]), int(a[3])};
}

void Layer::draw(Graphics& g, float delta) const
{
    const bool high = g.getInternalContext().getPhysicalPixelScaleFactor() > 1.01f;
    auto transform = AffineTransform::scale(high ? 0.5f : 1.f)
                         .translated(bounds.getPosition().toFloat())
                         .rotated(degreesToRadians(delta), pivot.x, pivot.y);
    g.drawImageTransformed(images[high], transform);
}

Artwork::Artwork()
{
    MemoryInputStream input(BinaryData::panel_zip, BinaryData::panel_zipSize, false);
    ZipFile zip(input);
    auto open = [&](const String& name)
    { return std::unique_ptr<InputStream>(zip.createStreamForEntry(zip.getIndexOfFileName(name))); };
    layout = JSON::parse(open("layout-manifest.json")->readEntireStreamAsString());
    for (auto& entry : layout["layers"].getDynamicObject()->getProperties())
    {
        const auto& meta = entry.value;
        auto& layer = layers[entry.name.toString()];
        layer.bounds = rect(meta["bounds"]);
        layer.angle = float(meta["angle"]);
        const auto& p = meta["pivot"];
        if (p.isArray())
            layer.pivot = {float(p[0]), float(p[1])};
        for (int i = 0; i < 2; ++i)
        {
            auto stream = open(meta["file"].toString() + "@" + String(i + 1) + "x.png");
            layer.images[i] = PNGImageFormat().decodeImage(*stream);
            jassert(layer.images[i].isValid());
        }
    }
}

float Artwork::meterAngle(float level) const
{
    const auto& marks = layout["ticks"];
    // A -18 dBFS sine has mean absolute amplitude 2/pi times its peak.
    const float db = Decibels::gainToDecibels(level * MathConstants<float>::halfPi) + 18.f;
    for (int i = 1; i < marks.size(); ++i)
    {
        const auto& a = marks[i - 1];
        const auto& b = marks[i];
        if (db <= float(b[0]))
            return jmap(jmax(db, float(a[0])), float(a[0]), float(b[0]), float(a[1]), float(b[1]));
    }
    return float(marks[marks.size() - 1][1]);
}
} // namespace nt1
