#pragma once
#include "PluginEditor.h"
#include <fstream>

namespace nt1
{
inline bool gesture(Editor& editor, Component& c, Point<int> point, int drag = 0)
{
    const auto local = c.getLocalPoint(c.getParentComponent(), point);
    auto* target = editor.getComponentAt(editor.getLocalPoint(&c, local));
    if (target != &c || !c.isEnabled())
        return false;
    const auto now = Time::getCurrentTime();
    const MouseEvent down(Desktop::getInstance().getMainMouseSource(), local.toFloat(),
                          ModifierKeys::leftButtonModifier, 1.f, 0.f, 0.f, 0.f, 0.f, &c, &c, now,
                          local.toFloat(), now, 1, drag != 0);
    c.mouseDown(down);
    const auto end = down.withNewPosition(local.translated(0, -drag).toFloat());
    if (drag)
        c.mouseDrag(end);
    c.mouseUp(end);
    return true;
}

inline bool checkKnobs(Editor& editor, Tape& tape, OwnedArray<Slider>& sliders)
{
    std::ofstream log("validation/gestures.csv");
    log << "width,id,from_host,after_drag,after_host_write\n";
    for (int width : {840, 1260, 1659, 3318})
    {
        editor.setSize(width, width * 4 / 7);
        int index = 0;
        for (const auto& knob : param::knobs)
        {
            auto* param = tape.state.getParameter(knob.id);
            auto& s = *sliders[index++];
            param->setValueNotifyingHost(.25f);
            const auto fromHost = s.valueToProportionOfLength(s.getValue());
            const bool hit = gesture(editor, s, s.getBounds().getCentre(), 36);
            const auto afterDrag = param->getValue();
            param->setValueNotifyingHost(.875f);
            const auto back = s.valueToProportionOfLength(s.getValue());
            log << width << ',' << knob.id << ',' << fromHost << ',' << afterDrag << ',' << back << std::endl;
            if (!hit || !param->isAutomatable() || std::abs(fromHost - .25) > 1.e-5 || afterDrag <= .25f ||
                std::abs(back - .875) > 1.e-5)
                return false;
            param->setValueNotifyingHost(.5f);
        }
    }
    editor.setSize(1659, 948);
    return bool(log);
}

inline bool checkSwitch(Editor& editor, Tape& tape, Key& cpu, Key& gpu, PanelButtons& buttons,
                        const std::function<bool(String, float)>& save)
{
    if (!tape.meters.gpuCompiled)
        return !gpu.isEnabled();
    std::ofstream out("validation/switch.txt");
    const int latency = tape.getLatencySamples();
    MidiBuffer midi;
    AudioBuffer<float> block(2, 256);
    auto process = [&]
    {
        block.clear();
        block.setSample(0, 0, .2f);
        tape.processBlock(block, midi);
        buttons.refresh();
    };
    process();
    for (auto* k : {&gpu, &cpu, &gpu, &cpu})
    {
        const int start = tape.meters.gpuJobs;
        const bool want = k == &gpu;
        if (!gesture(editor, *k, k->hit.getCentre()))
        {
            out << "hit failed " << k->getName() << '\n';
            return false;
        }
        for (int i = 0; i < 400; ++i)
        {
            Thread::sleep(5);
            process();
            if (k->getToggleState() && (!want || tape.meters.gpuJobs > start))
                break;
        }
        if (want && !save("gpu", 1.f))
            return false;
        out << k->getName() << " requested=" << tape.preferences.requestGpu.load()
            << " jobs=" << tape.meters.gpuJobs - start << " selected=" << k->getToggleState()
            << " pdc=" << tape.getLatencySamples() << std::endl;
        if (tape.preferences.requestGpu != want || !k->getToggleState() ||
            (want && tape.meters.gpuJobs == start) || tape.getLatencySamples() != latency)
            return false;
    }
    return bool(out);
}
} // namespace nt1
