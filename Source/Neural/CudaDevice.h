#pragma once
#include "Gru.h"

namespace nt1
{
inline constexpr int frames = 128;
inline constexpr int hqFrames = 256;
struct Job
{
    bool hq = false;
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
    bool open(int device, const Weights<16>* weights, const Weights<32>* weightsHq = nullptr);
    bool run(Job& job);
    int deviceCount = 0;
    char name[256]{};

private:
    Job* memory = nullptr;
    Weights<16>* models = nullptr;
    Weights<32>* modelsHq = nullptr;
};
} // namespace nt1
