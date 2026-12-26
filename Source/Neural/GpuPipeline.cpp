#include "GpuPipeline.h"
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>
#ifdef NT1_CUDA
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <pthread.h>
#include <sched.h>
#endif
#endif

namespace nt1
{
#ifdef NT1_CUDA
#ifdef _WIN32
// std::this_thread::sleep_for can take 15 ms on Windows, longer than the whole delay line.
class ShortSleep
{
public:
    ~ShortSleep()
    {
        if (timer)
            CloseHandle(timer);
    }
    void wait() noexcept
    {
        LARGE_INTEGER due;
        due.QuadPart = -2000; // 200 us in units of 100 ns
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
            WaitForSingleObject(timer, INFINITE);
        else
            Sleep(1);
    }
    static void idle() noexcept { Sleep(5); }

private:
    HANDLE timer =
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
};

inline void raiseWorkerPriority() noexcept
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
}
#else
// Linux hrtimers provide microsecond sleep precision without platform waitable timers.
class ShortSleep
{
public:
    void wait() noexcept { std::this_thread::sleep_for(std::chrono::microseconds(200)); }
    static void idle() noexcept { std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
};

inline void raiseWorkerPriority() noexcept
{
    // Best-effort real-time priority when permitted (e.g. audio group rtprio); harmless no-op otherwise.
    sched_param param{};
    param.sched_priority = 10;
    pthread_setschedparam(pthread_self(), SCHED_RR, &param);
}
#endif

// One thread serves every plugin instance in the process and runs their batches together.
class GpuPipeline::Worker
{
public:
    static std::shared_ptr<Worker> get()
    {
        static std::mutex guard;
        static std::weak_ptr<Worker> shared;
        const std::scoped_lock lock(guard);
        auto worker = shared.lock();
        if (!worker)
            shared = worker = std::make_shared<Worker>();
        return worker;
    }

    // Never called from the audio thread.
    void add(GpuPipeline& p)
    {
        const std::scoped_lock lock(mutex);
        clients.push_back({&p});
    }
    void remove(GpuPipeline& p)
    {
        const std::scoped_lock lock(mutex);
        std::erase_if(clients, [&](const Client& c) { return c.pipeline == &p; });
    }

private:
    struct Client
    {
        GpuPipeline* pipeline;
        int failedDevice = -1;
        unsigned attempt = 0;
        bool serving = false;
    };

    static void drop(GpuPipeline& p) noexcept
    {
        for (auto& s : p.slots)
            if (s.owner.load(std::memory_order_acquire) == Owner::worker)
                s.owner.store(Owner::audio, std::memory_order_release);
    }

    // The next batch whose starting state is known.
    static Slot* pending(GpuPipeline& p) noexcept
    {
        Slot* found = nullptr;
        for (auto& s : p.slots)
        {
            if (s.owner.load(std::memory_order_acquire) != Owner::worker)
                continue;
            // Read after owner, or a chain that started meanwhile would look stale.
            if (s.chain != p.chain.load(std::memory_order_acquire))
            {
                s.owner.store(Owner::audio, std::memory_order_release);
                continue;
            }
            if (!s.head)
            {
                auto& before = p.slot(s.sequence - 1);
                if (before.owner.load(std::memory_order_acquire) != Owner::completed ||
                    before.sequence != s.sequence - 1 || before.chain != s.chain)
                    continue;
                std::copy_n(&before.job.state[0][0][0], sizeof(Job::state) / sizeof(float),
                            &s.job.state[0][0][0]);
            }
            found = &s;
            break;
        }
        return found;
    }

    bool ready(Client& c)
    {
        auto& p = *c.pipeline;
        const int device = p.preferences.device;
        const auto attempt = p.preferences.retry.load();
        if (!p.preferences.requestGpu)
        {
            p.meters.gpu = Backend::cpu;
            p.meters.activeDevice = -1;
            c.failedDevice = -1;
            drop(p);
            return false;
        }
        // A failed device is retried only after a new selection.
        if (c.failedDevice == device && c.attempt == attempt)
        {
            drop(p);
            return false;
        }
        if (p.meters.gpu != Backend::gpu || p.meters.activeDevice != device)
        {
            p.meters.gpu = Backend::preparing;
            auto& cuda = device >= 0 && device < int(std::size(devices)) ? devices[device] : invalid;
            bool ok = cuda != nullptr;
            if (!ok)
            {
                cuda = std::make_unique<CudaDevice>();
                ok = cuda->open(device);
            }
            p.meters.devices = cuda->deviceCount;
            ok = ok && cuda->load(p.bank, *p.weights);
            if (!ok)
            {
                // Other instances may still be playing from this device.
                if (std::none_of(clients.begin(), clients.end(),
                                 [&](const Client& o) { return o.pipeline->meters.activeDevice == device; }))
                    cuda.reset();
                fail(c, device, attempt);
                return false;
            }
            c.failedDevice = -1;
            p.meters.activeDevice = device;
            p.meters.gpu = Backend::gpu;
        }
        return true;
    }

    static void fail(Client& c, int device, unsigned attempt)
    {
        c.failedDevice = device;
        c.attempt = attempt;
        c.pipeline->meters.activeDevice = -1;
        c.pipeline->meters.gpu = Backend::unavailable;
        drop(*c.pipeline);
    }

    bool serve()
    {
        const std::scoped_lock lock(mutex);
        bool busy = false;
        serving = false;
        for (auto& c : clients)
            serving |= c.serving = ready(c);
        for (int d = 0; d < int(std::size(devices)); ++d)
        {
            Slot* batch[maxJobs];
            Job* jobs[maxJobs];
            int count = 0;
            for (auto& c : clients)
                if (count < maxJobs && c.serving && c.pipeline->meters.activeDevice == d)
                    if (auto* s = pending(*c.pipeline))
                    {
                        batch[count] = s;
                        jobs[count++] = &s->job;
                    }
            if (count == 0)
                continue;
            busy = true;
            if (devices[d] && devices[d]->run(jobs, count))
                for (int n = 0; n < count; ++n)
                    batch[n]->owner.store(Owner::completed, std::memory_order_release);
            else
            {
                devices[d].reset();
                for (auto& c : clients)
                    if (c.serving && c.pipeline->meters.activeDevice == d)
                        fail(c, d, c.pipeline->preferences.retry);
            }
        }
        // Later clients go first next time when there are more than one launch can hold.
        if (clients.size() > size_t(maxJobs))
            std::rotate(clients.begin(), clients.begin() + maxJobs, clients.end());
        return busy;
    }

    std::mutex mutex;
    std::vector<Client> clients;
    bool serving = false;
    std::unique_ptr<CudaDevice> devices[8], invalid;
    std::jthread thread{[this](std::stop_token stop)
                        {
                            ShortSleep sleep;
                            // A busy session must not keep finished batches from the audio thread.
                            raiseWorkerPriority();
                            while (!stop.stop_requested())
                                if (!serve())
                                {
                                    if (serving)
                                        sleep.wait();
                                    else
                                        ShortSleep::idle();
                                }
                        }};
};
#else
class GpuPipeline::Worker
{
public:
    static std::shared_ptr<Worker> get() { return nullptr; }
    void add(GpuPipeline&) {}
    void remove(GpuPipeline&) {}
};
#endif

GpuPipeline::GpuPipeline(CpuNeuralBackend& backend, Telemetry& telemetry, const Preferences& prefs, int rate,
                         int maximumBlock)
    : latency(delay(maximumBlock)), preferences(prefs), cpu(backend), meters(telemetry),
      bank(rate == 44100   ? 0
           : rate == 48000 ? 1
                           : 2),
      batchesPerSecond(rate / frames), weights(new Bank{{cpu.chow.slow.weights, cpu.chow.fast.weights,
                                                         cpu.akai.slow.weights, cpu.akai.fast.weights},
                                                        {cpu.chowHq.slow.weights, cpu.chowHq.fast.weights,
                                                         cpu.akaiHq.slow.weights, cpu.akaiHq.fast.weights}}),
      worker(Worker::get())
{
    meters.gpu = preferences.requestGpu ? Backend::preparing : Backend::cpu;
    if (worker)
        worker->add(*this);
}

GpuPipeline::~GpuPipeline()
{
    if (worker)
        worker->remove(*this);
}

void GpuPipeline::reset() noexcept
{
    // Batches still in flight belong to an old chain and are ignored.
    chain.fetch_add(1, std::memory_order_acq_rel);
    active = joined = filling = false;
    reading = nullptr;
    sequence += std::size(slots);
    position = 0;
    sinceGpu = batchesPerSecond;
    meters.effective = Backend::cpu;
    std::fill_n(line, latency, Frame{});
}

void GpuPipeline::copyState(Job& job, bool toCpu) noexcept
{
    const auto copy = [&](auto& pair)
    {
        int speed = 0;
        for (auto* profile : {&pair.slow, &pair.fast})
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& state = profile->channel[ch].state;
                float* gpu = job.state[speed][ch];
                if (toCpu)
                    std::copy_n(gpu, state.size(), state.begin());
                else
                    std::copy_n(state.begin(), state.size(), gpu);
            }
            ++speed;
        }
    };
    if (job.hq)
        copy(job.akai ? cpu.akaiHq : cpu.chowHq);
    else
        copy(job.akai ? cpu.akai : cpu.chow);
}

// Hands a run of delayed input to the GPU. The CPU state here is the state before the first batch, and the
// CPU keeps playing until the results catch up.
void GpuPipeline::start(uint64_t due) noexcept
{
    if (meters.gpu != Backend::gpu || meters.activeDevice != preferences.device)
        return;
    const auto& model = slot(due).job;
    for (auto n = due; n < sequence; ++n)
    {
        const auto& s = slot(n);
        if (s.sequence != n || !s.eligible || s.job.hq != model.hq || s.job.akai != model.akai ||
            s.owner.load(std::memory_order_acquire) == Owner::worker)
            return;
    }
    copyState(slot(due).job, false);
    const auto id = chain.fetch_add(1, std::memory_order_acq_rel) + 1;
    for (auto n = due; n < sequence; ++n)
    {
        auto& s = slot(n);
        s.head = n == due;
        s.chain = id;
        s.owner.store(Owner::worker, std::memory_order_release);
    }
    first = due;
    tail = sequence - 1;
    active = true;
    joined = false;
}

void GpuPipeline::beginBatch(bool allowed) noexcept
{
    const auto due = sequence - uint64_t(latency / frames);
    auto* previous = reading;
    const bool continuing = active;
    reading = nullptr;
    if (active && (!allowed || due > tail))
        active = false;
    if (active)
    {
        const auto owner = slot(due).owner.load(std::memory_order_acquire);
        if (owner == Owner::completed)
        {
            reading = &slot(due);
            joined = true;
        }
        else
        {
            if (joined)
                ++meters.underruns;
            // End the chain when the worker returned the batch without running it, or is more than one batch
            // behind. A new chain skips the batches the CPU already played. One large host block asks for
            // several batches at once, so a new chain first gets that many batches of time.
            const bool behind = slot(due - 1).owner.load(std::memory_order_acquire) == Owner::worker;
            const bool settling = !joined && due < first + uint64_t(latency / frames);
            active = owner == Owner::worker && (settling || !behind);
        }
    }
    if (previous && !reading)
        copyState(previous->job, true);
    if (!active)
    {
        if (continuing)
            chain.fetch_add(1, std::memory_order_acq_rel);
        joined = false;
        if (allowed)
            start(due);
    }
    if (reading)
    {
        ++meters.gpuJobs;
        sinceGpu = 0;
    }
    else
        sinceGpu = std::min(sinceGpu + 1, batchesPerSecond);
    // Hosts that render ahead ask for several blocks at once, and the CPU fills in single batches. Those do
    // not change the display. The tooltip counts them.
    meters.effective = allowed && sinceGpu < batchesPerSecond ? Backend::gpu : Backend::cpu;

    auto& input = slot(sequence);
    filling = input.owner.load(std::memory_order_acquire) != Owner::worker;
    if (filling)
    {
        input.owner.store(Owner::audio, std::memory_order_relaxed);
        input.sequence = sequence;
        input.eligible = allowed;
        input.job.bank = bank;
    }
}

void GpuPipeline::endBatch() noexcept
{
    auto& s = slot(sequence);
    const auto& before = slot(sequence - 1);
    if (active && filling && s.eligible && tail == sequence - 1 && s.job.hq == before.job.hq &&
        s.job.akai == before.job.akai)
    {
        s.head = false;
        s.chain = chain.load(std::memory_order_relaxed);
        tail = sequence;
        s.owner.store(Owner::worker, std::memory_order_release);
    }
    ++sequence;
}

Frame GpuPipeline::exchange(const Frame& input, int channels, bool allowed) noexcept
{
    const int i = position % frames;
    if (i == 0)
        beginBatch(allowed);
    if (filling)
    {
        auto& s = slot(sequence);
        const bool akai = input.akai == 1.f;
        if (i == 0)
        {
            s.job.hq = input.hq;
            s.job.akai = akai;
        }
        s.eligible = s.eligible && allowed && input.live && !input.priming && (akai || input.akai == 0.f) &&
                     s.job.hq == input.hq && s.job.akai == akai;
        for (int ch = 0; ch < 2; ++ch)
            if (input.hq)
                std::copy_n(input.x[ch], 2, s.job.input[ch] + 2 * i);
            else
                s.job.input[ch][i] = input.x[ch][0];
    }
    Frame output = line[position];
    line[position] = input;
    if (reading)
    {
        const auto& job = reading->job;
        const auto predict = [&](const auto& pair)
        {
            const int count = job.hq ? 2 : 1;
            for (int ch = 0; ch < channels; ++ch)
                for (int sub = 0; sub < count; ++sub)
                {
                    const float slow = job.output[0][ch][count * i + sub] - pair.slow.offset;
                    const float fast = job.output[1][ch][count * i + sub] - pair.fast.offset;
                    output.y[ch][sub] = slow + output.settings.speed * (fast - slow);
                }
        };
        if (job.hq)
            predict(job.akai ? cpu.akaiHq : cpu.chowHq);
        else
            predict(job.akai ? cpu.akai : cpu.chow);
        output.predicted = true;
    }
    position = (position + 1) % latency;
    if (i == frames - 1)
        endBatch();
    return output;
}
} // namespace nt1
