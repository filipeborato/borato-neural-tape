#include "PluginProcessor.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <numeric>
#include <thread>

namespace
{
using Clock = std::chrono::steady_clock;
using Time = std::chrono::duration<double>;

bool check(Tape& tape, int rate, int block, int channels, std::ostream& out)
{
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer(channels, block);
    constexpr int count = 40;
    const auto latency = tape.getLatencySamples();
    tape.setNonRealtime(true);
    tape.reset();
    juce::AudioBuffer<float> reference(channels, count * block);
    reference.clear();
    for (int i = 0; i < reference.getNumSamples(); ++i)
        for (int ch = 0; ch < channels; ++ch)
            reference.setSample(ch, i, i == 0 ? 1.f : .3f * std::sin((ch + 1) * i * .131f));
    tape.processBlock(reference, midi);
    if (reference.getMagnitude(0, 0, latency) != 0 || reference.getMagnitude(0, latency, 256) < .1f)
        return false;
    tape.setNonRealtime(false);
    tape.reset();
    int jobs = tape.meters.gpuJobs, missed = tape.meters.underruns;
    const auto start = Clock::now();
    const double deadline = double(block) / rate;
    float error = 0;
    std::array<double, count> times{};
    for (int n = 0; n < count; ++n)
    {
        std::this_thread::sleep_until(start + Time(deadline * n));
        for (int i = 0; i < block; ++i)
            for (int ch = 0; ch < channels; ++ch)
                buffer.setSample(
                    ch, i, n * block + i == 0 ? 1.f : .3f * std::sin((ch + 1) * (n * block + i) * .131f));
        auto before = Clock::now();
        tape.processBlock(buffer, midi);
        times[n] = Time(Clock::now() - before).count();
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < block; ++i)
            {
                const float d = std::abs(buffer.getSample(ch, i) - reference.getSample(ch, n * block + i));
                if (!std::isfinite(d))
                    return false;
                error = std::max(error, d);
            }
    }
    std::sort(times.begin(), times.end());
    out << rate << ',' << block << ',' << channels << ',' << latency << ',' << tape.meters.gpuJobs - jobs
        << ',' << tape.meters.underruns - missed << ',' << tape.meters.mismatches << ',' << error << ','
        << std::accumulate(times.begin(), times.end(), 0.) * 1e6 / count << ',' << times[37] * 1e6 << ','
        << times.back() * 1e6 << ','
        << std::count_if(times.begin(), times.end(), [&](double t) { return t > deadline; }) << std::endl;
    const int expected = (count * block - latency) / nt1::frames;
    const int observed = (tape.meters.gpuJobs - jobs) + (tape.meters.underruns - missed);
    return error < 5e-5f && observed == (tape.meters.gpu == nt1::Backend::gpu ? expected : 0);
}
} // namespace

bool checkPipeline()
{
    Tape tape;
    if (!tape.meters.gpuCompiled)
        return true;
    std::ofstream out("validation/pipeline.csv");
    out << "rate,frames,channels,pdc,gpu_jobs,late_or_missing,mismatches,max_error,mean_us,p95_us,worst_us,"
           "misses\n";
    tape.state.getParameter("bias")->setValueNotifyingHost(.2f);
    tape.preferences.requestGpu = true;
    for (int rate : {44100, 48000, 96000})
    {
        tape.prepareToPlay(rate, 1024);
        for (int i = 0; i < 500 && tape.meters.gpu == nt1::Backend::preparing; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (tape.meters.gpu != nt1::Backend::gpu || tape.getLatencySamples() != nt1::GpuPipeline::delay(1024))
            return false;
        for (int channels : {1, 2})
            for (int frames : {64, 128, 256, 512, 1024})
                if (!check(tape, rate, frames, channels, out))
                    return false;
        if (tape.meters.gpuJobs == 0 || tape.meters.mismatches != 0)
            return false;
    }
    tape.preferences.device = 999;
    tape.prepareToPlay(48000, 256);
    for (int i = 0; i < 500 && tape.meters.gpu == nt1::Backend::preparing; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (tape.meters.gpu != nt1::Backend::unavailable || !check(tape, 48000, 256, 2, out) ||
        tape.meters.gpuJobs != 0 || tape.meters.effective != nt1::Backend::cpu)
        return false;
    // Akai uses the same CPU fallback when the device fails.
    tape.selectFamily(nt1::Family::akai);
    tape.prepareToPlay(48000, 256);
    if (!check(tape, 48000, 256, 2, out) || tape.meters.akaiMix != 1.f || tape.meters.gpuJobs != 0 ||
        tape.meters.effective != nt1::Backend::cpu)
        return false;
    tape.selectFamily(nt1::Family::chow);
    tape.prepareToPlay(48000, 256);
    // Change device without re-preparing the host after a failed open.
    tape.preferences.device = 0;
    for (int i = 0; i < 500 && tape.meters.gpu != nt1::Backend::gpu; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (tape.meters.gpu != nt1::Backend::gpu || !check(tape, 48000, 256, 2, out) || tape.meters.gpuJobs <= 0)
        return false;

    // Verify CPU vs live CUDA GPU parity across all 10 factory presets at 48 kHz (STD and HQ).
    juce::MidiBuffer settleMidi;
    juce::AudioBuffer<float> settle(2, 2048);
    for (int p = 0; p < tape.presets.count(); ++p)
    {
        tape.presets.applyPreset(p);
        tape.setNonRealtime(true);
        settle.clear();
        tape.processBlock(settle, settleMidi);
        if (!check(tape, 48000, 256, 2, out))
            return false;
    }
    tape.state.getParameter(nt1::param::quality)->setValueNotifyingHost(1.f);
    for (int rate : {44100, 48000, 96000})
    {
        tape.prepareToPlay(rate, 256);
        for (int i = 0; i < 500 && tape.meters.gpu == nt1::Backend::preparing; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (tape.meters.gpu != nt1::Backend::gpu || !check(tape, rate, 256, 2, out))
            return false;
    }

    // Akai must consume real CUDA batches with its own weights, Bias included.
    tape.selectFamily(nt1::Family::akai);
    tape.state.getParameter("bias")->setValueNotifyingHost(.2f);
    for (float speed : {0.f, 1.f})
        for (float hq : {0.f, 1.f})
            for (int rate : {44100, 48000, 96000})
            {
                tape.state.getParameter(nt1::param::speed)->setValueNotifyingHost(speed);
                tape.state.getParameter(nt1::param::quality)->setValueNotifyingHost(hq);
                tape.prepareToPlay(rate, 256);
                for (int i = 0; i < 500 && tape.meters.gpu == nt1::Backend::preparing; ++i)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                if (tape.meters.gpu != nt1::Backend::gpu || !check(tape, rate, 256, 2, out) ||
                    tape.meters.akaiMix != 1.f || tape.meters.gpuJobs <= 0 || tape.meters.mismatches != 0)
                    return false;
            }
    // Family changes during playback must never consume the other family's batch.
    juce::AudioBuffer<float> live(2, 256);
    for (int n = 0; n < 120; ++n)
    {
        tape.selectFamily(n / 12 % 2 ? nt1::Family::akai : nt1::Family::chow);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                live.setSample(ch, i, .3f * std::sin((n * 256 + i) * .131f));
        tape.processBlock(live, settleMidi);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    return tape.meters.mismatches == 0 && tape.meters.gpuJobs > 0;
}
