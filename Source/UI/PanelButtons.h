#pragma once
#include "Key.h"
#include "../Parameters/ParameterLayout.h"
#include "../Telemetry.h"

namespace nt1
{
class PanelButtons
{
public:
    PanelButtons(Component&, const Artwork&, param::State&, Preferences&, const Telemetry&);
    bool refresh();
    bool isFast() const { return fast.getToggleState(); }

private:
    friend bool capture();
    void chooseBackend(bool);
    void select(const char* id, float value);
    void diagnostics();
    param::State& params;
    Preferences& preferences;
    const Telemetry& status;
    Key cpu, gpu, power, slow, fast, standard, high;
};
} // namespace nt1
