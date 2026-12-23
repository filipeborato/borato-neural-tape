#pragma once
#include "Gru.h"

namespace nt1
{
inline constexpr int frames = 128;
struct Job
{
    float state[2][2][16];
    float input[2][frames];
    float output[2][2][frames];
};

class CudaDevice
{
public:
    CudaDevice() = default;
    ~CudaDevice();
    CudaDevice(const CudaDevice&) = delete;
    bool open(int device, const Weights<16>* weights);
    bool run(Job& job);
    int deviceCount = 0;
    char name[256]{};

private:
    Job* memory = nullptr;
    Weights<16>* models = nullptr;
};
} // namespace nt1
