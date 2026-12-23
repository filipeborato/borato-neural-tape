#include "GpuPipeline.h"
#include <chrono>

namespace nt1
{
GpuPipeline::GpuPipeline(CpuNeuralBackend& backend, Telemetry& telemetry, const Preferences& prefs,
                         int maximumBlock)
    : latency(delay(maximumBlock)), preferences(prefs), cpu(backend), meters(telemetry),
      models{cpu.slow.weights, cpu.fast.weights}
{
    meters.gpu = preferences.requestGpu ? Backend::preparing : Backend::cpu;
    worker = std::jthread([this](std::stop_token stop) { run(stop); });
}

void GpuPipeline::run(std::stop_token stop)
{
#ifdef NT1_CUDA
    using namespace std::chrono_literals;
    while (!stop.stop_requested())
    {
        if (!preferences.requestGpu)
        {
            meters.gpu = Backend::cpu;
            std::this_thread::sleep_for(5ms);
            continue;
        }
        meters.gpu = Backend::preparing;
        const int device = preferences.device;
        const auto attempt = preferences.retry.load();
        const auto selected = [&]
        { return !stop.stop_requested() && preferences.requestGpu && preferences.device == device; };
        CudaDevice cuda;
        bool ok = cuda.open(device, models);
        meters.devices = cuda.deviceCount;
        if (ok)
        {
            meters.activeDevice = device;
            meters.gpu = Backend::gpu;
        }
        while (ok && selected())
        {
            bool found = false;
            for (auto& slot : slots)
            {
                if (slot.owner.load(std::memory_order_acquire) != Owner::worker)
                    continue;
                if (slot.device == device)
                    ok = cuda.run(slot.audio);
                if (!ok || slot.device != device)
                    slot.owner.store(Owner::idle, std::memory_order_release);
                else
                    slot.owner.store(Owner::completed, std::memory_order_release);
                if (!ok)
                    break;
                found = true;
            }
            if (!found)
                std::this_thread::sleep_for(200us);
        }
        meters.gpu = Backend::unavailable;
        meters.activeDevice = -1;
        // A failed device is retried only after a new selection.
        while (selected() && preferences.retry == attempt)
            std::this_thread::sleep_for(5ms);
    }
#endif
}

void GpuPipeline::reset() noexcept
{
    // Old jobs may still be in flight. Sequence tags exclude them after reset.
    sequence += 16;
    meters.effective = Backend::cpu;
    primed = position = 0;
    read = write = nullptr;
    std::fill_n(line, latency, Frame{});
}

void GpuPipeline::begin(bool request) noexcept
{
    if (position % frames != 0)
        return;
    write = read = nullptr;
    const int depth = latency / frames;
    auto& output = slots[(sequence + 16 - depth) % 16];
    const int device = preferences.device;
    const bool ready = request && meters.gpu == Backend::gpu && meters.activeDevice == device;
    if (!ready)
        primed = 0;
    if (ready && primed == depth)
    {
        if (output.owner.load(std::memory_order_acquire) == Owner::completed &&
            output.sequence == sequence - depth && output.device == device)
            read = &output;
        else
            ++meters.underruns;
    }
    meters.effective = read ? Backend::gpu : Backend::cpu;
    if (!ready)
        return;

    // A busy input slot is a missing result at its deadline, not a new warm-up.
    primed = std::min(depth, primed + 1);
    auto& input = slots[sequence % 16];
    if (input.owner.load(std::memory_order_acquire) == Owner::worker)
        return;
    input.owner.store(Owner::idle, std::memory_order_relaxed);
    write = &input;
    write->sequence = sequence;
    write->device = device;
    for (int ch = 0; ch < 2; ++ch)
    {
        std::copy_n(cpu.slow.channel[ch].state.begin(), width, write->audio.state[0][ch]);
        std::copy_n(cpu.fast.channel[ch].state.begin(), width, write->audio.state[1][ch]);
    }
}

void GpuPipeline::push(int ch, float x) noexcept
{
    if (write)
        write->audio.input[ch][position % frames] = x;
}

Frame GpuPipeline::exchange(Frame input, int channels, bool offline) noexcept
{
    Frame output = line[position];
    line[position] = input;
    if (offline || !preferences.requestGpu)
    {
        read = write = nullptr;
        primed = 0;
        if (meters.effective != Backend::cpu)
            meters.effective = Backend::cpu;
    }
    if (read)
    {
        float processed[2]{};
        for (int ch = 0; ch < channels; ++ch)
        {
            const float slow = read->audio.output[0][ch][position % frames] - cpu.slow.offset;
            const float fast = read->audio.output[1][ch][position % frames] - cpu.fast.offset;
            const float y = slow + output.settings.speed * (fast - slow);
            if (std::abs(y - output.neural[ch]) < 5.e-5f)
                processed[ch] = y;
            else
            {
                ++meters.mismatches;
                meters.effective = Backend::cpu;
                read = nullptr;
                break;
            }
        }
        if (read)
            std::copy_n(processed, channels, output.neural);
    }
    position = (position + 1) % latency;
    if (position % frames == 0)
    {
        if (write)
            write->owner.store(Owner::worker, std::memory_order_release);
        if (read)
            ++meters.gpuJobs;
        ++sequence;
    }
    return output;
}
} // namespace nt1
