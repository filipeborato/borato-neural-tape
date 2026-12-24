#include "PresetBar.h"

namespace nt1
{
PresetBar::MenuLook::MenuLook()
{
    setColour(PopupMenu::backgroundColourId, Colour(0xff191715));
    setColour(PopupMenu::textColourId, Colour(0xfff5ece0));
    setColour(PopupMenu::headerTextColourId, Colour(0xffffb429));
    setColour(PopupMenu::highlightedBackgroundColourId, Colour(0xffb84410));
    setColour(PopupMenu::highlightedTextColourId, Colour(0xfffff9ee));
    setColour(AlertWindow::backgroundColourId, Colour(0xff1c1917));
    setColour(AlertWindow::textColourId, Colour(0xfff5ece0));
    setColour(AlertWindow::outlineColourId, Colour(0xff5b544c));
}

PresetBar::NameButton::NameButton() : Button("preset-name")
{
    setComponentID("preset-name");
    setBounds(694, 26, 297, 34);
    setTooltip("Select preset");
}

void PresetBar::NameButton::paintButton(Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced(1.f, 1.f);
    if (over || down)
    {
        g.setColour(Colour(down ? 0x26ffb429 : 0x16ffffff));
        g.fillRoundedRectangle(area, 3.5f);
    }

    g.setColour(modified ? Colour(0xffffb429) : Colour(0xfff5ece0));
#if JUCE_WINDOWS
    g.setFont(Font(FontOptions("Segoe UI", 18.f, Font::bold)));
#else
    g.setFont(Font(FontOptions(18.f, Font::bold)));
#endif
    auto textArea = getLocalBounds().reduced(12, 0).withTrimmedRight(18);
    g.drawFittedText(label, textArea, Justification::centredLeft, 1);

    // Dropdown chevron
    Path chevron;
    const float cx = float(getWidth() - 16);
    const float cy = float(getHeight()) * 0.5f - 2.f;
    chevron.startNewSubPath(cx - 4.5f, cy);
    chevron.lineTo(cx, cy + 5.f);
    chevron.lineTo(cx + 4.5f, cy);
    g.setColour(Colour(0xffc9bfb2));
    g.strokePath(chevron, PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

PresetBar::PresetBar(Component& panel, const Artwork& art, PresetManager& manager)
    : presets(manager), prev(art, "preset-prev"), next(art, "preset-next"), save(art, "preset-save")
{
    for (auto* c : std::initializer_list<Component*>{&prev, &next, &save, &nameButton})
        panel.addAndMakeVisible(c);
    prev.setTooltip("Previous preset");
    next.setTooltip("Next preset");
    save.setTooltip("Save current settings as a user preset");
    nameButton.setLookAndFeel(&*menuLook);

    prev.onClick = [this]
    {
        presets.stepPreset(-1);
        refresh();
    };
    next.onClick = [this]
    {
        presets.stepPreset(1);
        refresh();
    };
    save.onClick = [this] { promptSaveUserPreset(); };
    nameButton.onClick = [this] { openPresetMenu(); };
    refresh();
}

PresetBar::~PresetBar()
{
    nameButton.setLookAndFeel(nullptr);
}

void PresetBar::refresh()
{
    const String nextLabel = presets.displayLabel();
    const bool nextModified = presets.isModified();
    save.setToggleState(nextModified, dontSendNotification);
    if (nameButton.label != nextLabel || nameButton.modified != nextModified)
    {
        nameButton.label = nextLabel;
        nameButton.modified = nextModified;
        nameButton.repaint();
    }
}

void PresetBar::openPresetMenu()
{
    presets.refreshUserPresets();
    PopupMenu menu;
    menu.setLookAndFeel(&*menuLook);

    const auto& all = presets.allPresets();
    const int active = presets.currentIndex();
    menu.addSectionHeader("Factory Presets");
    bool addedUserHeader = false;
    PopupMenu deleteMenu;
    int userCount = 0;

    for (int i = 0; i < int(all.size()); ++i)
    {
        const auto& preset = all[size_t(i)];
        if (!preset.factory && !addedUserHeader)
        {
            menu.addSeparator();
            menu.addSectionHeader("User Presets");
            addedUserHeader = true;
        }
        menu.addItem(i + 1, preset.name, true, i == active);
        if (!preset.factory)
        {
            ++userCount;
            deleteMenu.addItem(10000 + i, preset.name);
        }
    }

    menu.addSeparator();
    menu.addItem(9001, "Save User Preset...");
    if (userCount > 0)
        menu.addSubMenu("Delete User Preset", deleteMenu);

    Component::SafePointer<NameButton> safe(&nameButton);
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&nameButton).withMinimumWidth(nameButton.getWidth()),
                       [this, safe](int choice)
                       {
                           if (!safe || choice == 0)
                               return;
                           if (choice == 9001)
                               promptSaveUserPreset();
                           else if (choice >= 10000)
                           {
                               presets.deleteUserPreset(choice - 10000);
                               refresh();
                           }
                           else
                           {
                               presets.applyPreset(choice - 1);
                               refresh();
                           }
                       });
}

void PresetBar::promptSaveUserPreset()
{
    String suggestion = presets.currentName();
    if (suggestion.isEmpty())
        suggestion = "My Preset";
    else
    {
        const int idx = presets.currentIndex();
        if (idx >= 0 && presets.allPresets()[size_t(idx)].factory)
            suggestion << " Custom";
    }

    auto* dialog = new AlertWindow("Save User Preset", "Enter a name for this user preset:", MessageBoxIconType::NoIcon);
    dialog->setLookAndFeel(&*menuLook);
    dialog->addTextEditor("name", suggestion, "Preset name:");
    dialog->addButton("Save", 1, KeyPress(KeyPress::returnKey));
    dialog->addButton("Cancel", 0, KeyPress(KeyPress::escapeKey));

    Component::SafePointer<NameButton> safe(&nameButton);
    dialog->enterModalState(
        true,
        ModalCallbackFunction::create(
            [this, safe, dialog](int result)
            {
                if (!safe || result != 1)
                    return;
                const String chosen = dialog->getTextEditorContents("name").trim();
                if (!presets.saveUserPreset(chosen))
                {
                    AlertWindow::showMessageBoxAsync(
                        MessageBoxIconType::WarningIcon, "Save User Preset",
                        "Please choose a non-empty name that does not overwrite a factory preset.",
                        "OK", &nameButton);
                }
                refresh();
            }),
        true);
}
} // namespace nt1
