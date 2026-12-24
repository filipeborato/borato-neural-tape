#include "PluginEditor.h"
#include "UI/Panel.h"

namespace nt1
{
Editor::Editor(Tape& tape) : AudioProcessorEditor(tape), processor(tape)
{
    addAndMakeVisible(panel);
    panel.setSize(1659, 948);
    panel.addAndMakeVisible(display);
    display.onClick = [this] { openModelMenu(); };
    bindKnobs();
    timerCallback();
    setResizable(true, false);
    setResizeLimits(840, 480, 3318, 1896);
    getConstrainer()->setFixedAspectRatio(1659.0 / 948);
    setSize(1260, 720);
    startTimerHz(30);
}

Editor::~Editor()
{
    stopTimer();
    for (auto* slider : sliders)
        slider->setLookAndFeel(nullptr);
}

void Editor::resized()
{
    panel.setTransform(AffineTransform::scale(getWidth() / 1659.f, getHeight() / 948.f));
}

void Editor::paint(Graphics& g)
{
    g.addTransform(panel.getTransform());
    Panel::draw(g, art, rotation, meters);
}

void Editor::bindKnobs()
{
    for (auto knob : param::knobs)
    {
        auto& s = *sliders.add(new Slider(knob.layer));
        s.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
        s.setLookAndFeel(&look);
        s.setBounds(art[String(knob.layer) + "-control-rotating"].bounds.expanded(2));
        panel.addAndMakeVisible(s);
        attachments.add(new AudioProcessorValueTreeState::SliderAttachment(processor.state, knob.id, s));
        s.setComponentID(knob.id);
        s.setDoubleClickReturnValue(true, knob.initial);
        s.onValueChange = [this, &s]
        {
            display.readout = String(s.getValue(), s.getMinimum() < 0 ? 1 : 2);
            display.repaint();
            readoutUntil = Time::getMillisecondCounterHiRes() + 1100;
        };
    }
}

bool Editor::akaiAvailable() const
{
    const bool hq = processor.state.getRawParameterValue(param::quality)->load() > .5f;
    const bool fast = processor.state.getRawParameterValue(param::speed)->load() > .5f;
    return processor.meters.akai[hq][fast].load();
}

void Editor::openModelMenu()
{
    PopupMenu menu;
    const bool akai = processor.preferences.family == Family::akai;
    const bool available = akaiAvailable();
    menu.addSectionHeader("MODEL");
    menu.addItem(1, "CHOWTape", true, !akai);
    menu.addItem(2, buttons.isFast() ? "Akai 4000D  /  Maxell 7.5 IPS" : "Akai 4000D  /  Scotch 3.75 IPS",
                 available, akai);
    if (!available)
        menu.addSectionHeader(buttons.isFast() ? "No pack at this rate" : "Select 7.5 IPS to use Akai");
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&display),
                       [safe = Component::SafePointer<Editor>(this)](int item)
                       {
                           if (safe && (item == 1 || (item == 2 && safe->akaiAvailable())))
                               safe->processor.selectFamily(item == 1 ? Family::chow : Family::akai);
                       });
}

void Editor::timerCallback()
{
    const auto powered = buttons.refresh();
    presetBar.refresh();
    const auto& m = processor.meters;
    const bool akai = processor.preferences.family == Family::akai;
    const bool pending = m.akaiMix.load() != (akai ? 1.f : 0.f);
    const String label = m.dry ? "DRY" : pending ? "..." : akai ? "AKAI 4000D" : "CHOWTAPE";
    String tip = "MODEL - Select tape model";
    if (m.effective == Backend::unavailable)
        tip += ". Unsupported sample rate. Dry audio.";
    else if (akai && !akaiAvailable())
        tip += ". Akai unavailable. Select Maxell 7.5 IPS.";
    else if (pending)
        tip += akai ? ". Switching to Akai 4000D." : ". Switching to CHOWTape.";
    else if (akai)
        tip += buttons.isFast() ? ". Akai 4000D, Maxell 7.5 IPS." : ". Akai 4000D, Scotch 3.75 IPS.";
    display.setTooltip(tip);
    display.setTitle(tip);
    for (auto* slider : sliders)
        if (slider->getComponentID() == "bias")
        {
            slider->setTooltip(akai ? "Modelled Bias from published Maxell UD curves. Left is brighter and "
                                      "dirtier, right is darker. Centre is the captured sound."
                                    : "Tape Bias, calibrated against CHOWTape.");
        }
    String status;
    if (!pending && !m.dry && processor.preferences.requestGpu && processor.meters.gpuCompiled &&
        processor.meters.effective == Backend::cpu)
        status = processor.meters.gpu == Backend::unavailable ? "CPU" : "...";
    if (display.powered != powered || display.status != status || display.model != label)
    {
        display.model = label;
        display.powered = powered;
        display.status = status;
        display.repaint();
    }
    const auto now = Time::getMillisecondCounterHiRes();
    if (now >= readoutUntil && display.readout.isNotEmpty())
    {
        display.readout.clear();
        display.repaint();
    }
    if (display.powered)
    {
        const float speed = buttons.isFast() ? 90.f : 45.f;
        rotation = std::fmod(rotation + speed * float((now - lastTime) * 0.001), 360.f);
        panel.repaint(560, 110, 640, 290);
    }
    lastTime = now;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto next = art.meterAngle(display.powered ? processor.meters.output[ch].load() : 0.f);
        if (meters[ch] != next)
        {
            meters[ch] = next;
            panel.repaint(rect(art.layout["clips"][ch == 0 ? "vu-left" : "vu-right"]));
        }
    }
}

} // namespace nt1

juce::AudioProcessorEditor* Tape::createEditor()
{
#if NT1_TESTS
    if (juce::JUCEApplicationBase::isStandaloneApp() &&
        juce::JUCEApplication::getCommandLineParameterArray().contains("--nt1-validate"))
    {
        extern void validateStandalone();
        juce::MessageManager::callAsync([] { validateStandalone(); });
    }
#endif
    return new nt1::Editor(*this);
}
