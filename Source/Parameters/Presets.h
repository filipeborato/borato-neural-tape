#pragma once
#include "ParameterLayout.h"
#include <optional>
#include <vector>

namespace nt1
{
struct PresetValues
{
    float inputDb = 0.f;
    float driveDb = 0.f;
    float bias = .5f;
    float mix = .5f;
    float outputDb = 0.f;
    float wow = 0.f;
    float flutter = 0.f;
    float hiss = 0.f;
    int tapeSpeed = 1; // 0 = 3.75 IPS, 1 = 7.5 IPS
};

struct Preset
{
    juce::String name;
    bool factory = false;
    PresetValues values{};
    juce::File file;
};

class PresetManager
{
public:
    explicit PresetManager(param::State&, juce::File userDirectory = defaultUserDirectory());

    static juce::File defaultUserDirectory();
    static const std::vector<Preset>& factoryPresets();
    static juce::String toXmlString(const Preset&);
    static std::optional<Preset> fromXmlString(const juce::String&);

    void refreshUserPresets();
    const std::vector<Preset>& allPresets() const noexcept { return presets; }
    int count() const noexcept { return int(presets.size()); }
    int currentIndex() const noexcept;
    const juce::String& currentName() const noexcept { return selectedName; }
    bool isModified() const noexcept;
    juce::String displayLabel() const;

    bool applyPreset(int index);
    bool applyPresetByName(const juce::String& name);
    void stepPreset(int delta);
    bool saveUserPreset(const juce::String& name);
    bool deleteUserPreset(int index);

    PresetValues readCurrentValues() const noexcept;
    void syncFromState(const juce::ValueTree& stateTree);
    void writeToState(juce::ValueTree& stateTree) const;

private:
    static bool matches(const PresetValues& a, const PresetValues& b) noexcept;
    static juce::String sanitizeFileName(const juce::String& name);
    bool isFactoryName(const juce::String& name) const;

    param::State& state;
    juce::File userDir;
    std::vector<Preset> presets;
    juce::String selectedName;
};
} // namespace nt1
