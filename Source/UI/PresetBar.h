#pragma once
#include "Key.h"
#include "../Parameters/Presets.h"

namespace nt1
{
class PresetBar
{
public:
    PresetBar(Component& panel, const Artwork& art, PresetManager& manager);
    ~PresetBar();
    void refresh();

private:
    friend bool capture();
    struct NameButton final : Button
    {
        NameButton();
        void paintButton(Graphics&, bool over, bool down) override;
        String label{"Default"};
        bool modified = false;
    };

    struct MenuLook final : LookAndFeel_V4
    {
        MenuLook();
    };

    void openPresetMenu();
    void promptSaveUserPreset();

    PresetManager& presets;
    SharedResourcePointer<MenuLook> menuLook;
    Key prev, next, save;
    NameButton nameButton;
};
} // namespace nt1
