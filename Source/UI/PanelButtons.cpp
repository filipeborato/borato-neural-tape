#include "PanelButtons.h"

namespace nt1
{
PanelButtons::PanelButtons(Component& panel, const Artwork& art, param::State& state, Preferences& prefs,
                           const Telemetry& data)
    : params(state), preferences(prefs), status(data), cpu(art, "cpu-toggle"), gpu(art, "gpu-toggle"),
      power(art, "power-switch"), slow(art, "speed-375"), fast(art, "speed-75"), standard(art, "quality-std"),
      high(art, "quality-hq")
{
    for (auto* key : {&cpu, &gpu, &power, &slow, &fast, &standard, &high})
        panel.addAndMakeVisible(key);
    standard.setTooltip("Standard quality (GRU16, 1x sample rate)");
    high.setTooltip("High quality (GRU32, 2x oversampling)");
    cpu.onClick = [this] { chooseBackend(false); };
    gpu.onClick = [this] { chooseBackend(true); };
    power.onClick = [this] { select(param::bypass, 1.f - params.getParameter(param::bypass)->getValue()); };
    slow.onClick = [this] { select(param::speed, 0); };
    fast.onClick = [this] { select(param::speed, 1); };
    standard.onClick = [this] { select(param::quality, 0); };
    high.onClick = [this] { select(param::quality, 1); };
}

void PanelButtons::chooseBackend(bool useGpu)
{
    const int count = status.devices.load();
    if (useGpu && preferences.requestGpu && count > 0)
        preferences.device = (preferences.device + 1) % count;
    if (useGpu && status.gpu == Backend::unavailable)
        ++preferences.retry;
    preferences.requestGpu = useGpu;
    params.processor.updateHostDisplay(AudioProcessor::ChangeDetails{}.withNonParameterStateChanged(true));
    refresh();
}

void PanelButtons::select(const char* id, float value)
{
    auto* p = params.getParameter(id);
    p->beginChangeGesture();
    p->setValueNotifyingHost(value);
    p->endChangeGesture();
    refresh();
}

bool PanelButtons::refresh()
{
    const auto backend = status.effective.load();
    const bool akai = preferences.family == Family::akai;
    gpu.setEnabled(status.gpuCompiled && backend != Backend::unavailable);
    const bool on = params.getRawParameterValue(param::bypass)->load() < .5f;
    const bool ips = params.getRawParameterValue(param::speed)->load() > .5f;
    const bool hq = params.getRawParameterValue(param::quality)->load() > .5f;
    cpu.setToggleState(backend == Backend::cpu, dontSendNotification);
    gpu.setToggleState(backend == Backend::gpu, dontSendNotification);
    power.setToggleState(on, dontSendNotification);
    const bool slowReady = !akai || status.akai[hq][0];
    slow.setEnabled(slowReady);
    slow.setTooltip(!slowReady ? "No Akai pack at 3.75 IPS." : akai ? "Scotch 3.75 IPS" : "3.75 IPS");
    fast.setTooltip(akai ? "Maxell 7.5 IPS" : "7.5 IPS");
    slow.setToggleState(!ips, dontSendNotification);
    fast.setToggleState(ips, dontSendNotification);
    standard.setToggleState(!hq, dontSendNotification);
    high.setToggleState(hq, dontSendNotification);
    diagnostics();
    return on;
}

void PanelButtons::diagnostics()
{
    cpu.setTooltip(status.effective == Backend::unavailable
                       ? String("Unsupported sample rate. Dry audio.")
                       : String(status.hq ? "NT-1 HQ GRU32 2x / " : "NT-1 STD GRU16 / ") +
                             String(status.rate.load()) + " Hz / PDC " + String(status.latency.load()) +
                             " / CUDA jobs " + String(status.gpuJobs.load()) + " / late " +
                             String(status.underruns.load()));
    if (!status.gpuCompiled)
        gpu.setTooltip("CPU build");
    else if (status.effective == Backend::unavailable)
        gpu.setTooltip("Unsupported sample rate. Dry audio.");
    else if (!preferences.requestGpu)
        gpu.setTooltip("Use CUDA while audio is running.");
    else if (status.gpu == Backend::preparing || status.gpu == Backend::cpu)
        gpu.setTooltip("CUDA warm-up");
    else if (status.gpu == Backend::unavailable && status.latency != 0)
        gpu.setTooltip("CUDA unavailable. CPU fallback. Click to retry.");
    else if (preferences.device != status.activeDevice.load())
        gpu.setTooltip("CUDA " + String(preferences.device.load()) + " requested.");
    else if (status.effective != Backend::gpu)
        gpu.setTooltip("CUDA ready. CPU until live CUDA audio arrives. Offline uses CPU.");
    else
        gpu.setTooltip("CUDA " + String(status.activeDevice.load()) + " + CPU safety path");
}
} // namespace nt1
