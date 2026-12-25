#include "Presets.h"
#include "../DSP/TapeTransport.h"
#include <cmath>

namespace nt1
{
using namespace juce;

namespace
{
struct SoundParamSpec
{
    const char* id;
    float PresetValues::* field;
    float minimum;
    float maximum;
};

inline constexpr SoundParamSpec soundParams[]{
    {"inputDb", &PresetValues::inputDb, -12.f, 12.f},
    {"driveDb", &PresetValues::driveDb, -12.f, 12.f},
    {"bias", &PresetValues::bias, 0.f, 1.f},
    {"mix", &PresetValues::mix, 0.f, 1.f},
    {"outputDb", &PresetValues::outputDb, -12.f, 12.f},
    {"wow", &PresetValues::wow, 0.f, 1.f},
    {"flutter", &PresetValues::flutter, 0.f, 1.f},
    {"hiss", &PresetValues::hiss, 0.f, 1.f},
};
} // namespace

PresetManager::PresetManager(param::State& s, File userDirectory)
    : state(s), userDir(std::move(userDirectory))
{
    refreshUserPresets();
}

File PresetManager::defaultUserDirectory()
{
    return File::getSpecialLocation(File::userApplicationDataDirectory)
        .getChildFile("Borato Company")
        .getChildFile("Borato NT-1")
        .getChildFile("Presets");
}

const std::vector<Preset>& PresetManager::factoryPresets()
{
    static const std::vector<Preset> bank{
        {"Studio Master", true, {0.5f, 1.5f, 0.32f, 1.00f, 1.45f, 0.00f, 0.00f, 0.00f, 1}, {}},
        {"Analog Glue", true, {2.8f, 6.2f, 0.48f, 0.88f, -0.03f, 0.00f, 0.00f, 0.02f, 1}, {}},
        {"Warm Reel", true, {2.0f, 4.8f, 0.60f, 1.00f, -0.22f, 0.44f, 0.28f, 0.08f, 0}, {}},
        {"Driven Tape", true, {4.5f, 9.5f, 0.45f, 1.00f, -0.73f, 0.44f, 0.39f, 0.05f, 1}, {}},
        {"Vintage Console", true, {1.5f, 3.2f, 0.26f, 1.00f, 0.70f, 0.00f, 0.00f, 0.03f, 1}, {}},
        {"Worn Tape", true, {1.5f, 7.0f, 0.70f, 1.00f, 0.42f, 0.65f, 0.51f, 0.42f, 0}, {}},
        {"Dream Reel", true, {0.8f, 3.2f, 0.56f, 1.00f, 0.80f, 0.66f, 0.44f, 0.14f, 0}, {}},
        {"Lo-Fi Archive", true, {3.2f, 9.0f, 0.78f, 1.00f, -0.70f, 0.76f, 0.62f, 0.85f, 0}, {}},
        {"Parallel Tape", true, {5.5f, 10.5f, 0.42f, 0.42f, 0.18f, 0.00f, 0.00f, 0.00f, 1}, {}},
        {"Neutral Reference", true, {0.0f, 0.0f, 0.50f, 1.00f, 1.80f, 0.00f, 0.00f, 0.00f, 1}, {}},
    };
    return bank;
}

String PresetManager::toXmlString(const Preset& preset)
{
    XmlElement root("NT1Preset");
    root.setAttribute("version", 3);
    root.setAttribute("name", preset.name);
    for (const auto& spec : soundParams)
    {
        auto* node = root.createNewChildElement("PARAM");
        node->setAttribute("id", spec.id);
        node->setAttribute("value", double(preset.values.*spec.field));
    }
    auto* speedNode = root.createNewChildElement("PARAM");
    speedNode->setAttribute("id", param::speed);
    speedNode->setAttribute("value", preset.values.tapeSpeed);
    return root.toString();
}

std::optional<Preset> PresetManager::fromXmlString(const String& xmlText)
{
    auto xml = XmlDocument::parse(xmlText);
    if (!xml || !xml->hasTagName("NT1Preset"))
        return std::nullopt;
    const int version = xml->getIntAttribute("version", 0);
    if (version < 1 || version > 3)
        return std::nullopt;
    const String name = xml->getStringAttribute("name").trim();
    if (name.isEmpty())
        return std::nullopt;

    Preset preset;
    preset.name = name;
    preset.factory = false;
    preset.values = PresetValues{};

    for (auto* child : xml->getChildWithTagNameIterator("PARAM"))
    {
        const String id = child->getStringAttribute("id");
        if (!child->hasAttribute("value"))
            return std::nullopt;
        const double raw = child->getDoubleAttribute("value");
        if (!std::isfinite(raw))
            return std::nullopt;
        if (id == param::speed)
        {
            preset.values.tapeSpeed = raw >= 0.5 ? 1 : 0;
            continue;
        }
        for (const auto& spec : soundParams)
        {
            if (id == spec.id)
            {
                preset.values.*spec.field = jlimit(spec.minimum, spec.maximum, float(raw));
                break;
            }
        }
    }
    // Version 2 reversed the CHOWTape Bias knob.
    if (version < 2)
        preset.values.bias = 1 - preset.values.bias;
    // Version 3 replaced the two sines behind Wow and Flutter.
    if (version < 3)
    {
        const bool fast = preset.values.tapeSpeed > 0;
        preset.values.wow = convertTransportKnob(preset.values.wow, false, fast);
        preset.values.flutter = convertTransportKnob(preset.values.flutter, true, fast);
    }
    return preset;
}

void PresetManager::refreshUserPresets()
{
    presets = factoryPresets();
    if (!userDir.isDirectory())
        return;
    Array<File> files;
    userDir.findChildFiles(files, File::findFiles, false, "*.xml");
    files.sort();
    for (const auto& file : files)
    {
        if (auto loaded = fromXmlString(file.loadFileAsString()))
        {
            if (isFactoryName(loaded->name))
                continue;
            loaded->file = file;
            loaded->factory = false;
            presets.push_back(std::move(*loaded));
        }
    }
}

int PresetManager::currentIndex() const noexcept
{
    if (selectedName.isEmpty())
        return -1;
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].name == selectedName)
            return int(i);
    return -1;
}

PresetValues PresetManager::readCurrentValues() const noexcept
{
    PresetValues v;
    for (const auto& spec : soundParams)
        if (auto* raw = state.getRawParameterValue(spec.id))
            v.*spec.field = raw->load(std::memory_order_relaxed);
    if (auto* spd = state.getRawParameterValue(param::speed))
        v.tapeSpeed = spd->load(std::memory_order_relaxed) >= 0.5f ? 1 : 0;
    return v;
}

bool PresetManager::matches(const PresetValues& a, const PresetValues& b) noexcept
{
    constexpr float eps = 1e-3f;
    if (a.tapeSpeed != b.tapeSpeed)
        return false;
    for (const auto& spec : soundParams)
        if (std::abs(a.*spec.field - b.*spec.field) > eps)
            return false;
    return true;
}

bool PresetManager::isModified() const noexcept
{
    const int idx = currentIndex();
    if (idx < 0)
        return false;
    return !matches(readCurrentValues(), presets[size_t(idx)].values);
}

String PresetManager::displayLabel() const
{
    const int idx = currentIndex();
    if (idx >= 0)
        return presets[size_t(idx)].name + (isModified() ? " *" : "");
    static const PresetValues defaults{};
    return matches(readCurrentValues(), defaults) ? String("Default") : String("Custom");
}

bool PresetManager::applyPreset(int index)
{
    if (index < 0 || index >= int(presets.size()))
        return false;
    const auto& preset = presets[size_t(index)];
    for (const auto& spec : soundParams)
    {
        if (auto* p = state.getParameter(spec.id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(preset.values.*spec.field));
            p->endChangeGesture();
        }
    }
    if (auto* speedParam = state.getParameter(param::speed))
    {
        speedParam->beginChangeGesture();
        speedParam->setValueNotifyingHost(preset.values.tapeSpeed > 0 ? 1.f : 0.f);
        speedParam->endChangeGesture();
    }
    if (auto* q = state.getParameter(param::quality))
        q->setValueNotifyingHost(0.f);
    selectedName = preset.name;
    state.processor.updateHostDisplay(AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    return true;
}

bool PresetManager::applyPresetByName(const String& name)
{
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].name == name)
            return applyPreset(int(i));
    return false;
}

void PresetManager::stepPreset(int delta)
{
    if (presets.empty() || delta == 0)
        return;
    const int n = int(presets.size());
    const int cur = currentIndex();
    int next = 0;
    if (cur < 0)
        next = delta > 0 ? 0 : n - 1;
    else
        next = ((cur + delta) % n + n) % n;
    applyPreset(next);
}

String PresetManager::sanitizeFileName(const String& name)
{
    String out;
    for (int i = 0; i < name.length(); ++i)
    {
        const juce_wchar ch = name[i];
        if (CharacterFunctions::isLetterOrDigit(ch) || ch == ' ' || ch == '-' || ch == '_')
            out << ch;
        else
            out << '_';
    }
    return out.trim();
}

bool PresetManager::isFactoryName(const String& name) const
{
    for (const auto& p : factoryPresets())
        if (p.name.equalsIgnoreCase(name.trim()))
            return true;
    return false;
}

bool PresetManager::saveUserPreset(const String& rawName)
{
    const String name = rawName.trim();
    if (name.isEmpty() || isFactoryName(name))
        return false;
    const String safe = sanitizeFileName(name);
    if (safe.isEmpty())
        return false;
    if (!userDir.createDirectory())
        return false;

    Preset preset;
    preset.name = name;
    preset.factory = false;
    preset.values = readCurrentValues();
    const File target = userDir.getChildFile(safe + ".xml");
    if (!target.replaceWithText(toXmlString(preset), false, false, "\n"))
        return false;
    refreshUserPresets();
    selectedName = name;
    state.processor.updateHostDisplay(AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    return true;
}

bool PresetManager::deleteUserPreset(int index)
{
    if (index < 0 || index >= int(presets.size()))
        return false;
    const auto& preset = presets[size_t(index)];
    if (preset.factory || !preset.file.existsAsFile())
        return false;
    if (!preset.file.deleteFile())
        return false;
    if (selectedName == preset.name)
        selectedName.clear();
    refreshUserPresets();
    state.processor.updateHostDisplay(AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    return true;
}

void PresetManager::syncFromState(const ValueTree& stateTree)
{
    selectedName = stateTree["preset"].toString().trim();
    if (selectedName.isNotEmpty() && currentIndex() < 0)
        selectedName.clear();
}

void PresetManager::writeToState(ValueTree& stateTree) const
{
    if (selectedName.isNotEmpty())
        stateTree.setProperty("preset", selectedName, nullptr);
    else
        stateTree.removeProperty("preset", nullptr);
}
} // namespace nt1
