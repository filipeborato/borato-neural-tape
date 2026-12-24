#pragma once
#include "DSP/AudioEngine.h"
#include "Parameters/Presets.h"

class Tape final : public juce::AudioProcessor
{
public:
    Tape();
    juce::AudioProcessorValueTreeState state;
    nt1::PresetManager presets{state};
    nt1::Telemetry meters;
    nt1::Preferences preferences;
    void reset() override { engine.reset(); }
    juce::AudioProcessorParameter* getBypassParameter() const override
    {
        return state.getParameter(nt1::param::bypass);
    }
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void prepareToPlay(double, int) override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.01; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void selectFamily(nt1::Family);
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

private:
    nt1::Parameters parameters{state};
    nt1::AudioEngine engine{meters, preferences};
};
