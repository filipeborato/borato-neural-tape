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

bool CudaDevice::open(int device, const Weights<16>* weights)
{
    cudaDeviceProp props{};
    if (cudaGetDeviceCount(&deviceCount) != cudaSuccess || device < 0 || device >= deviceCount ||
        cudaGetDeviceProperties(&props, device) != cudaSuccess || props.major < 8 ||
        cudaSetDevice(device) != cudaSuccess)
        return false;
    std::memcpy(name, props.name, sizeof name);
    if (cudaMalloc(&memory, sizeof(Job)) != cudaSuccess ||
        cudaMalloc(&models, 2 * sizeof(*models)) != cudaSuccess ||
        cudaMemcpy(models, weights, 2 * sizeof(*models), cudaMemcpyHostToDevice) != cudaSuccess)
        return false;
    Job warmup{};
    return run(warmup);
}

bool CudaDevice::run(Job& job)
{
    if (cudaMemcpy(memory, &job, sizeof(Job), cudaMemcpyHostToDevice) != cudaSuccess)
        return false;
    infer<<<dim3(2, 2), 16>>>(memory, models);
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
}
} // namespace nt1
