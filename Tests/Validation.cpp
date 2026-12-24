#include "Interaction.h"
namespace nt1
{
// Run on an isolated instance so test signals and settings never reach the audio device.
bool capture()
{
    Tape tape;
    Editor editor(tape);
    editor.stopTimer();
    editor.setVisible(true);
    auto save = [&](String name, float scale = 1.f)
    {
        auto image =
            editor.createComponentSnapshot(editor.getLocalBounds(), true, scale, SoftwareImageType());
        MemoryOutputStream png;
        return PNGImageFormat().writeImageToStream(image, png) &&
               File::getCurrentWorkingDirectory()
                   .getChildFile("validation/" + name + ".png")
                   .replaceWithData(png.getData(), png.getDataSize());
    };

    editor.setSize(1659, 948);
    tape.prepareToPlay(48000, 256);
    editor.timerCallback();
    if (!save("idle"))
        return false;
    editor.rotation = 0;
    for (auto* s : editor.sliders)
        s->setValue(s->proportionOfLengthToValue(0.5), sendNotificationSync);
    editor.display.readout.clear();
    for (auto& angle : editor.meters)
        angle = editor.art["vu-left-needle"].angle;
    if (!save("standalone@1x") || !save("standalone@2x", 2.f))
        return false;
    editor.setSize(1050, 600);
    if (!save("resized"))
        return false;
    editor.setSize(1659, 948);

    tape.selectFamily(Family::akai);
    AudioBuffer<float> silence(2, 4096);
    silence.clear();
    MidiBuffer events;
    tape.processBlock(silence, events);
    editor.timerCallback();
    if (editor.display.model != "AKAI 4000D" || !editor.sliders[2]->isEnabled() || !save("akai@1x") ||
        !save("akai@2x", 2.f))
        return false;
    for (int width : {840, 1260, 1659, 3318})
    {
        editor.setSize(width, width * 4 / 7);
        const auto centre =
            editor.getLocalPoint(&editor.display, editor.display.getLocalBounds().getCentre());
        if (editor.getComponentAt(centre) != &editor.display || !editor.display.getWantsKeyboardFocus())
            return false;
    }
    tape.selectFamily(Family::chow);
    tape.processBlock(silence, events);
    editor.timerCallback();
    auto& keys = editor.buttons;
    if (!checkKnobs(editor, tape, editor.sliders))
        return false;
    if (tape.meters.gpuCompiled)
    {
        if (!gesture(editor, keys.gpu, keys.gpu.hit.getCentre()))
            return false;
        editor.display.readout.clear();
        editor.timerCallback();
        if (editor.display.status != "..." || keys.gpu.getToggleState())
            return false;
        if (!gesture(editor, keys.cpu, keys.cpu.hit.getCentre()))
            return false;
        editor.timerCallback();
        if (editor.display.status.isNotEmpty())
            return false;
        editor.rotation = 0;
    }
    for (auto knob : param::knobs)
        tape.state.getParameter(knob.id)->setValueNotifyingHost(.875f);
    if (!save("automation"))
        return false;
    for (auto knob : param::knobs)
        tape.state.getParameter(knob.id)->setValueNotifyingHost(.5f);
    editor.display.readout.clear();
    if (!checkSwitch(editor, tape, keys.cpu, keys.gpu, keys, save))
        return false;
    auto click = [&](Key& key) { return gesture(editor, key, key.hit.getCentre()); };
    if (!click(keys.standard) || !keys.standard.getToggleState() ||
        editor.getComponentAt(keys.high.hit.getCentre()) != &keys.high)
        return false;
    if (!click(keys.slow) || keys.isFast() || !click(keys.fast) || !keys.isFast() || !keys.high.isEnabled() ||
        !click(keys.high) || !keys.high.getToggleState() || keys.standard.getToggleState() ||
        tape.state.getRawParameterValue(param::quality)->load() != 1.f || !click(keys.standard) ||
        !keys.standard.getToggleState() || keys.high.getToggleState() ||
        tape.state.getRawParameterValue(param::quality)->load() != 0.f ||
        tape.state.getParameter(param::quality)->isAutomatable())
        return false;
    tape.state.getParameter(param::speed)->setValueNotifyingHost(0.f);
    tape.state.getParameter(param::bypass)->setValueNotifyingHost(1.f);
    editor.timerCallback();
    if (keys.isFast() || editor.display.powered || keys.power.getToggleState())
        return false;
    if (!click(keys.power) || !keys.power.getToggleState())
        return false;
    editor.sliders[0]->setValue(3, sendNotificationSync);
    if (tape.state.getRawParameterValue("tapeSpeed")->load() != 0 ||
        tape.state.getRawParameterValue("quality")->load() != 0 ||
        std::abs(tape.state.getRawParameterValue("inputDb")->load() - 3) > .001f)
        return false;
    tape.prepareToPlay(48000, 256);
    MidiBuffer midi;
    AudioBuffer<float> block(2, 256);
    for (int n = 0; n < 100; ++n)
    {
        for (int i = 0; i < 256; ++i)
        {
            auto sine = float(std::sin(MathConstants<double>::twoPi * (256 * n + i) / 48));
            block.setSample(0, i, 0.055f * sine);
            block.setSample(1, i, 0.115f * sine);
        }
        tape.processBlock(block, midi);
    }
    editor.lastTime = Time::getMillisecondCounterHiRes() - 500;
    editor.timerCallback();
    if (editor.display.readout != "3.0" || !(editor.meters[0] < editor.meters[1]) || !save("signal"))
        return false;
    if (!click(keys.power))
        return false;
    editor.timerCallback();
    if (!save("bypass"))
        return false;

    auto& bar = editor.presetBar;
    if (editor.getComponentAt(bar.prev.hit.getCentre()) != &bar.prev ||
        editor.getComponentAt(bar.next.hit.getCentre()) != &bar.next ||
        editor.getComponentAt(bar.save.hit.getCentre()) != &bar.save ||
        editor.getComponentAt(bar.nameButton.getBounds().getCentre()) != &bar.nameButton)
        return false;
    if (!gesture(editor, bar.next, bar.next.hit.getCentre()))
        return false;
    editor.timerCallback();
    if (bar.nameButton.label != "Studio Master" || bar.nameButton.modified || bar.save.getToggleState())
        return false;
    if (!gesture(editor, bar.next, bar.next.hit.getCentre()) || tape.presets.currentName() != "Analog Glue")
        return false;
    if (!gesture(editor, bar.prev, bar.prev.hit.getCentre()) || tape.presets.currentName() != "Studio Master")
        return false;
    editor.sliders[0]->setValue(4.5, sendNotificationSync);
    editor.timerCallback();
    if (bar.nameButton.label != "Studio Master *" || !bar.nameButton.modified || !bar.save.getToggleState())
        return false;
    // Restore clean bypass/default params for state persistence check below.
    tape.state.getParameter(param::bypass)->setValueNotifyingHost(1.f);
    tape.state.getParameter(param::quality)->setValueNotifyingHost(0.f);
    editor.timerCallback();
    MemoryBlock state;
    tape.getStateInformation(state);
    for (auto rate : {44100., 48000., 96000., 192000.})
    {
        tape.setStateInformation(state.getData(), int(state.getSize()));
        if (tape.state.getRawParameterValue("bypass")->load() != 1 ||
            tape.state.getRawParameterValue("quality")->load() != 0)
            return false;
        tape.prepareToPlay(rate, 256);
        editor.timerCallback();
        if (keys.gpu.isEnabled() != (tape.meters.gpuCompiled && rate != 192000.))
            return false;
        // Model choice must not lock GPU or Bias.
        tape.preferences.family = Family::akai;
        editor.timerCallback();
        const bool biasOpen = editor.sliders[2]->isEnabled();
        const bool gpuOpen = keys.gpu.isEnabled() == (tape.meters.gpuCompiled && rate != 192000.);
        tape.preferences.family = Family::chow;
        editor.timerCallback();
        if (!biasOpen || !gpuOpen)
            return false;
        const int delay = tape.getLatencySamples();
        AudioBuffer<float> click(2, delay + 256);
        click.clear();
        click.setSample(0, 0, 1.f);
        tape.processBlock(click, midi);
        if (click.getSample(0, delay) != 1.f || click.getMagnitude(0, 0, delay) != 0 ||
            click.getMagnitude(0, delay + 1, 255) != 0)
            return false;
        for (int n = 0; n < 100; ++n)
        {
            for (auto* param : tape.getParameters())
                param->setValueNotifyingHost(float((n / 9) % 2));
            tape.preferences.family = n % 3 ? Family::chow : Family::akai;
            tape.preferences.requestGpu = tape.meters.gpuCompiled && n % 7 > 2;
            block.clear();
            block.setSample(1, 0, -1.f);
            tape.processBlock(block, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    if (!std::isfinite(block.getSample(ch, i)))
                        return false;
        }
    }
    return true;
}

} // namespace nt1

void validateStandalone()
{
    extern bool checkProcessing();
    extern bool checkPipeline();
    const bool soak = std::getenv("NT1_SOAK") || std::getenv("NT1_BURST");
    bool passed = soak || nt1::capture();
    // The other checks block this thread for minutes. Windows lets people close such a window, which ends the
    // test early and can even report success.
    for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
        juce::TopLevelWindow::getTopLevelWindow(i)->setVisible(false);
    passed = passed && (soak || checkProcessing()) && checkPipeline();
    juce::JUCEApplication::getInstance()->setApplicationReturnValue(passed ? 0 : 1);
    juce::JUCEApplication::quit();
}
