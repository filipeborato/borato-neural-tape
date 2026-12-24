#pragma once
#include "Gru.h"

struct CUevent_st;

namespace nt1
{
inline constexpr int frames = 128;
inline constexpr int hqFrames = 256;
inline constexpr int maxJobs = 64;
struct Job
{
    bool hq = false, akai = false;
    int bank = 0;
    // Recurrent state before the batch on entry, after it on return.
    float state[2][2][32];
    float input[2][hqFrames];
    float output[2][2][hqFrames];
};

// All packs of one host rate. Slow and fast per family, CHOWTape first.
struct Bank
{
    Weights<16> std[4];
    Weights<32> hq[4];
};

class CudaDevice
{
public:
    CudaDevice() = default;
    ~CudaDevice();
    CudaDevice(const CudaDevice&) = delete;
    bool open(int device);
    bool load(int bank, const Bank&);
    // Runs independent jobs together. STD and HQ jobs may be mixed.
    bool run(Job* const* jobs, int count);
    int deviceCount = 0;
    char name[256]{};

private:
    static constexpr int banks = 3;
    int index = -1;
    bool loaded[banks]{};
    Job* memory = nullptr;
    Job* staging = nullptr;
    Bank* models = nullptr;
    // Blocking event, so waiting for the GPU does not occupy a CPU core.
    CUevent_st* done = nullptr;
};
} // namespace nt1
