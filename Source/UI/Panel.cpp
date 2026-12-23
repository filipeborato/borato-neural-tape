#include "Panel.h"
#include "../Parameters/ParameterLayout.h"

namespace nt1
{
void Panel::draw(Graphics& g, const Artwork& art, float rotation, const float* meters)
{

    art["panel"].draw(g);
    if (g.clipRegionIntersects({0, 480, 1659, 468}))
        for (auto name : param::knobs)
        {
            const auto key = String(name.layer) + "-control-";
            art[key + "static-scale"].draw(g);
            art[key + "shadow"].draw(g);
        }
    if (!g.clipRegionIntersects({0, 90, 1240, 390}))
        return;
    art["transport-static"].draw(g);
    for (int ch = 0; ch < 2; ++ch)
    {
        const String side = ch == 0 ? "left" : "right";
        const auto reel = "reel-" + side + "-rotating";
        art[reel + "-shadow"].draw(g);
        art[reel + "-tape"].draw(g, rotation);
        art[reel].draw(g, rotation);
        art[reel + "-shine"].draw(g);
        art[reel + "-windows"].draw(g, rotation);
        art[reel + "-hub"].draw(g);

        const auto vu = "vu-" + side;
        for (auto part : {"-housing", "-light", "-scale"})
            art[vu + part].draw(g);
        {
            Graphics::ScopedSaveState saved(g);
            const auto& clip = art.layout["clips"][Identifier(vu)];
            Path path;
            path.addRoundedRectangle(rect(clip).toFloat(), float(clip[4]));
            g.reduceClipRegion(path);
            for (auto part : {"-needle-shadow", "-needle"})
            {
                const auto& layer = art[vu + part];
                layer.draw(g, meters[ch] - layer.angle);
            }
        }
        art[vu + "-glass"].draw(g);
    }
}

} // namespace nt1
