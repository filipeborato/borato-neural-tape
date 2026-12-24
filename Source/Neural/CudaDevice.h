#pragma once
#include "Gru.h"

namespace nt1
{
inline constexpr int frames = 128;
inline constexpr int hqFrames = 256;
struct Job
{
    bool hq = false, akai = false;
    float state[2][2][16];
    float stateHq[2][2][32];
    float input[2][hqFrames];
    float output[2][2][hqFrames];
};

class CudaDevice
{
public:
    CudaDevice() = default;
    ~CudaDevice();
    CudaDevice(const CudaDevice&) = delete;
    // Weights hold a slow and fast pack per family, CHOWTape first.
    bool open(int device, const Weights<16>* weights, const Weights<32>* weightsHq = nullptr,
              int families = 1);
    bool run(Job& job);
    int deviceCount = 0;
    char name[256]{};

private:
    Job* memory = nullptr;
    Weights<16>* models = nullptr;
    Weights<32>* modelsHq = nullptr;
    int loaded = 0;
};
} // namespace nt1
