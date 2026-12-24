#include "CudaDevice.h"
#include <cuda_runtime.h>
#include <chrono>
#include <cstring>
#include <thread>

namespace nt1
{
// One half warp per mono profile. Each lane owns one recurrent unit.
__global__ void infer(Job* job, const Weights<16>* weights)
{
    int ch = blockIdx.x, profile = blockIdx.y, i = threadIdx.x;
    auto& w = weights[profile];
    float h = job->state[profile][ch][i];
    constexpr unsigned mask = 0xffff;
    for (int t = 0; t < frames; ++t)
    {
        float r = w.recurrentBias[i], z = w.recurrentBias[i + 16], n = w.recurrentBias[i + 32];
#pragma unroll
        for (int k = 0; k < 16; ++k)
        {
            float v = __shfl_sync(mask, h, k, 16);
            r += v * w.recurrent[k][i];
            z += v * w.recurrent[k][16 + i];
            n += v * w.recurrent[k][32 + i];
        }
        float x = job->input[ch][t];
        r = 1.f / (1.f + expf(-(r + w.inputBias[i] + x * w.input[i])));
        z = 1.f / (1.f + expf(-(z + w.inputBias[i + 16] + x * w.input[i + 16])));
        n = tanhf(r * n + w.inputBias[i + 32] + x * w.input[i + 32]);
        h = n + z * (h - n);
        float sum = h * w.output[i];
        for (int j = 8; j > 0; j /= 2)
            sum += __shfl_down_sync(mask, sum, j, 16);
        if (i == 0)
            job->output[profile][ch][t] = sum + w.bias;
    }
}

// One full warp per mono profile for GRU32 HQ (2x oversampled). Each lane owns one recurrent unit.
__global__ void inferHq(Job* job, const Weights<32>* weights)
{
    int ch = blockIdx.x, profile = blockIdx.y, i = threadIdx.x;
    auto& w = weights[profile];
    float h = job->stateHq[profile][ch][i];
    constexpr unsigned mask = 0xffffffff;
    for (int t = 0; t < hqFrames; ++t)
    {
        float r = w.recurrentBias[i], z = w.recurrentBias[i + 32], n = w.recurrentBias[i + 64];
#pragma unroll
        for (int k = 0; k < 32; ++k)
        {
            float v = __shfl_sync(mask, h, k, 32);
            r += v * w.recurrent[k][i];
            z += v * w.recurrent[k][32 + i];
            n += v * w.recurrent[k][64 + i];
        }
        float x = job->input[ch][t];
        r = 1.f / (1.f + expf(-(r + w.inputBias[i] + x * w.input[i])));
        z = 1.f / (1.f + expf(-(z + w.inputBias[i + 32] + x * w.input[i + 32])));
        n = tanhf(r * n + w.inputBias[i + 64] + x * w.input[i + 64]);
        h = n + z * (h - n);
        float sum = h * w.output[i];
        for (int j = 16; j > 0; j /= 2)
            sum += __shfl_down_sync(mask, sum, j, 32);
        if (i == 0)
            job->output[profile][ch][t] = sum + w.bias;
    }
}

bool CudaDevice::open(int device, const Weights<16>* weights, const Weights<32>* weightsHq,
                      int families)
{
    cudaDeviceProp props{};
    if (cudaGetDeviceCount(&deviceCount) != cudaSuccess || device < 0 || device >= deviceCount ||
        cudaGetDeviceProperties(&props, device) != cudaSuccess || props.major < 8 ||
        cudaSetDevice(device) != cudaSuccess)
        return false;
    std::memcpy(name, props.name, sizeof name);
    loaded = families;
    const auto packs = size_t(2 * families);
    if (cudaMalloc(&memory, sizeof(Job)) != cudaSuccess ||
        cudaMalloc(&models, packs * sizeof(*models)) != cudaSuccess ||
        cudaMemcpy(models, weights, packs * sizeof(*models), cudaMemcpyHostToDevice) != cudaSuccess)
        return false;
    if (weightsHq != nullptr)
    {
        if (cudaMalloc(&modelsHq, packs * sizeof(*modelsHq)) != cudaSuccess ||
            cudaMemcpy(modelsHq, weightsHq, packs * sizeof(*modelsHq), cudaMemcpyHostToDevice) != cudaSuccess)
            return false;
    }
    Job warmup{};
    if (!run(warmup))
        return false;
    if (modelsHq != nullptr)
    {
        warmup.hq = true;
        if (!run(warmup))
            return false;
    }
    return true;
}

bool CudaDevice::run(Job& job)
{
    const int first = job.akai ? 2 : 0;
    if ((job.hq && modelsHq == nullptr) || first >= 2 * loaded)
        return false;
    if (cudaMemcpy(memory, &job, sizeof(Job), cudaMemcpyHostToDevice) != cudaSuccess)
        return false;
    if (job.hq)
        inferHq<<<dim3(2, 2), 32>>>(memory, modelsHq + first);
    else
        infer<<<dim3(2, 2), 16>>>(memory, models + first);
    if (cudaGetLastError() != cudaSuccess)
        return false;
    auto limit = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (true)
    {
        auto status = cudaStreamQuery(nullptr);
        if (status == cudaSuccess)
            break;
        if (status != cudaErrorNotReady || std::chrono::steady_clock::now() >= limit)
            return false;
        std::this_thread::yield();
    }
    return cudaMemcpy(&job, memory, sizeof(Job), cudaMemcpyDeviceToHost) == cudaSuccess;
}

CudaDevice::~CudaDevice()
{
    if (memory)
        cudaFree(memory);
    if (models)
        cudaFree(models);
    if (modelsHq)
        cudaFree(modelsHq);
}
} // namespace nt1
