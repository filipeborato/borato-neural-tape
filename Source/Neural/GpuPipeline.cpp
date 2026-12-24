#include "GpuPipeline.h"
#include <chrono>
#ifdef NT1_CUDA
#include <thread>
#endif

namespace nt1
{
struct GpuPipeline::Worker
{
#ifdef NT1_CUDA
    std::jthread thread;
#endif
};

GpuPipeline::GpuPipeline(CpuNeuralBackend& backend, Telemetry& telemetry, const Preferences& prefs,
                         int maximumBlock)
    : latency(delay(maximumBlock)), preferences(prefs), cpu(backend), meters(telemetry),
      models{cpu.chow.slow.weights, cpu.chow.fast.weights, cpu.akai.slow.weights, cpu.akai.fast.weights},
      modelsHq{cpu.chowHq.slow.weights, cpu.chowHq.fast.weights, cpu.akaiHq.slow.weights,
               cpu.akaiHq.fast.weights}
{
    meters.gpu = preferences.requestGpu ? Backend::preparing : Backend::cpu;
#ifdef NT1_CUDA
    worker = std::make_unique<Worker>();
    worker->thread = std::jthread(
        [this](std::stop_token stop)
        {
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
                bool ok = cuda.open(device, models, cpu.hqReady ? modelsHq : nullptr, 2);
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
        });
#endif
}

GpuPipeline::~GpuPipeline() = default;

void GpuPipeline::reset() noexcept
{
    // Old jobs may still be in flight. Sequence tags exclude them after reset.
    sequence += 16;
    meters.effective = Backend::cpu;
    primed = position = 0;
    read = write = nullptr;
    std::fill_n(line, latency, Frame{});
}

void GpuPipeline::begin(bool request, bool hq, bool akai) noexcept
{
    const int device = preferences.device;
    if (requested != request || high != hq || physical != akai || requestedDevice != device)
    {
        ++generation;
        requested = request;
        requestedDevice = device;
        high = hq;
        physical = akai;
        primed = 0;
        read = write = nullptr;
        meters.effective = Backend::cpu;
    }
    if (position % frames != 0)
        return;
    write = read = nullptr;
    const int depth = latency / frames;
    auto& output = slots[(sequence + 16 - depth) % 16];
    const bool ready =
        request && meters.gpu == Backend::gpu && meters.activeDevice == device && (!hq || cpu.hqReady);
    if (!ready)
        primed = 0;
    if (ready && primed == depth)
    {
        if (output.owner.load(std::memory_order_acquire) == Owner::completed &&
            output.sequence == sequence - depth && output.device == device && output.generation == generation)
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
    write->generation = generation;
    write->device = device;
    write->audio.hq = hq;
    write->audio.akai = akai;
    const auto& pair = akai ? cpu.akai : cpu.chow;
    const auto& pairHq = akai ? cpu.akaiHq : cpu.chowHq;
    for (int ch = 0; ch < 2; ++ch)
    {
        if (hq)
        {
            std::copy_n(pairHq.slow.channel[ch].state.begin(), hqWidth, write->audio.stateHq[0][ch]);
            std::copy_n(pairHq.fast.channel[ch].state.begin(), hqWidth, write->audio.stateHq[1][ch]);
        }
        else
        {
            std::copy_n(pair.slow.channel[ch].state.begin(), width, write->audio.state[0][ch]);
            std::copy_n(pair.fast.channel[ch].state.begin(), width, write->audio.state[1][ch]);
        }
    }
}

void GpuPipeline::push(int ch, float x) noexcept
{
    if (write)
        write->audio.input[ch][position % frames] = x;
}

void GpuPipeline::pushHq(int ch, float x0, float x1) noexcept
{
    if (write)
    {
        const int idx = 2 * (position % frames);
        write->audio.input[ch][idx] = x0;
        write->audio.input[ch][idx + 1] = x1;
    }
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
    const bool akai = output.akai == 1.f;
    if (read && (read->audio.hq != output.hq || read->audio.akai != akai))
    {
        read = nullptr;
        meters.effective = Backend::cpu;
    }
    if (read)
    {
        const auto& pair = akai ? cpu.akai : cpu.chow;
        const auto& pairHq = akai ? cpu.akaiHq : cpu.chowHq;
        const float speed = akai ? cpu.akaiSpeed(output.settings.speed, output.hq) : output.settings.speed;
        if (output.hq)
        {
            float processed[2][2]{};
            for (int ch = 0; ch < channels; ++ch)
            {
                for (int sub = 0; sub < 2; ++sub)
                {
                    const int idx = 2 * (position % frames) + sub;
                    const float slow = read->audio.output[0][ch][idx] - pairHq.slow.offset;
                    const float fast = read->audio.output[1][ch][idx] - pairHq.fast.offset;
                    const float y = slow + speed * (fast - slow);
                    if (std::abs(y - output.neuralHq[ch][sub]) < 5.e-5f)
                        processed[ch][sub] = y;
                    else
                    {
                        ++meters.mismatches;
                        meters.effective = Backend::cpu;
                        read = nullptr;
                        break;
                    }
                }
                if (!read)
                    break;
            }
            if (read)
                for (int ch = 0; ch < channels; ++ch)
                    std::copy_n(processed[ch], 2, output.neuralHq[ch]);
        }
        else
        {
            float processed[2]{};
            for (int ch = 0; ch < channels; ++ch)
            {
                const float slow = read->audio.output[0][ch][position % frames] - pair.slow.offset;
                const float fast = read->audio.output[1][ch][position % frames] - pair.fast.offset;
                const float y = slow + speed * (fast - slow);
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
