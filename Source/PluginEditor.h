#pragma once
#include "PluginProcessor.h"
#include "UI/Display.h"
#include "UI/PanelButtons.h"
#include "UI/PresetBar.h"
#include "UI/KnobLook.h"

namespace nt1
{
class Editor final : public AudioProcessorEditor, private Timer
{
public:
    explicit Editor(Tape&);
    ~Editor() override;
    void paint(Graphics&) override;
    void resized() override;

private:
    void bindKnobs();
    void openModelMenu();
    bool akaiAvailable() const;
    void timerCallback() override;
    friend bool capture();
    TooltipWindow tooltips{this, 700};
    Tape& processor;
    KnobLook look;
    const Artwork& art = *look.art;
    Component panel;
    Display display{art};
    OwnedArray<Slider> sliders;
    PanelButtons buttons{panel, art, processor.state, processor.preferences, processor.meters};
    PresetBar presetBar{panel, art, processor.presets};
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> attachments;
    float meters[2]{}, rotation = 0;
    double lastTime = Time::getMillisecondCounterHiRes(), readoutUntil = 0;
};

} // namespace nt1
