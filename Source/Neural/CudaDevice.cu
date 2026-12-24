#include "CudaDevice.h"
#include <cuda_runtime.h>
#include <cmath>
#include <cstring>

namespace nt1
{
// One block per mono profile and one lane per recurrent unit. z selects the job.
template <int N, int Length>
__device__ void inferBlock(Job* job, const Weights<N>* weights)
{
    const int ch = blockIdx.x, profile = blockIdx.y, i = threadIdx.x;
    auto& w = weights[profile];
    float h = job->state[profile][ch][i];
    constexpr unsigned mask = N == 32 ? 0xffffffff : 0xffff;
    for (int t = 0; t < Length; ++t)
    {
        float r = w.recurrentBias[i], z = w.recurrentBias[i + N], n = w.recurrentBias[i + 2 * N];
#pragma unroll
        for (int k = 0; k < N; ++k)
        {
            float v = __shfl_sync(mask, h, k, N);
            r += v * w.recurrent[k][i];
            z += v * w.recurrent[k][N + i];
            n += v * w.recurrent[k][2 * N + i];
        }
        float x = job->input[ch][t];
        r = 1.f / (1.f + expf(-(r + w.inputBias[i] + x * w.input[i])));
        z = 1.f / (1.f + expf(-(z + w.inputBias[i + N] + x * w.input[i + N])));
        n = tanhf(r * n + w.inputBias[i + 2 * N] + x * w.input[i + 2 * N]);
        h = n + z * (h - n);
        float sum = h * w.output[i];
        for (int j = N / 2; j > 0; j /= 2)
            sum += __shfl_down_sync(mask, sum, j, N);
        if (i == 0)
            job->output[profile][ch][t] = sum + w.bias;
    }
    job->state[profile][ch][i] = h;
}

__global__ void infer(Job* jobs, const Bank* banks)
{
    Job* job = jobs + blockIdx.z;
    inferBlock<16, frames>(job, banks[job->bank].std + (job->akai ? 2 : 0));
}

__global__ void inferHq(Job* jobs, const Bank* banks)
{
    Job* job = jobs + blockIdx.z;
    inferBlock<32, hqFrames>(job, banks[job->bank].hq + (job->akai ? 2 : 0));
}

bool CudaDevice::open(int device)
{
    cudaDeviceProp props{};
    if (cudaGetDeviceCount(&deviceCount) != cudaSuccess || device < 0 || device >= deviceCount ||
        cudaGetDeviceProperties(&props, device) != cudaSuccess || props.major < 8 ||
        cudaSetDevice(device) != cudaSuccess)
        return false;
    index = device;
    std::memcpy(name, props.name, sizeof name);
    return cudaMalloc(&memory, maxJobs * sizeof(Job)) == cudaSuccess &&
           cudaMalloc(&models, banks * sizeof(Bank)) == cudaSuccess &&
           cudaMallocHost(&staging, maxJobs * sizeof(Job)) == cudaSuccess &&
           cudaEventCreateWithFlags(&done, cudaEventBlockingSync) == cudaSuccess;
}

bool CudaDevice::load(int bank, const Bank& weights)
{
    if (loaded[bank])
        return true;
    if (cudaSetDevice(index) != cudaSuccess ||
        cudaMemcpy(models + bank, &weights, sizeof(Bank), cudaMemcpyHostToDevice) != cudaSuccess)
        return false;
    loaded[bank] = true;
    // Compile and warm both kernels before the first live batch.
    Job warm[2]{};
    warm[0].bank = warm[1].bank = bank;
    warm[1].hq = true;
    Job* jobs[]{warm, warm + 1};
    return run(jobs, 2);
}

bool CudaDevice::run(Job* const* jobs, int count)
{
    if (count < 1 || count > maxJobs || cudaSetDevice(index) != cudaSuccess)
        return false;
    // STD jobs first, so each kernel sees a contiguous range.
    int place[maxJobs], standard = 0, next = 0;
    for (int hq = 0; hq < 2; ++hq)
    {
        for (int n = 0; n < count; ++n)
            if (jobs[n]->hq == bool(hq))
                staging[place[n] = next++] = *jobs[n];
        if (hq == 0)
            standard = next;
    }
    const auto bytes = size_t(count) * sizeof(Job);
    if (cudaMemcpyAsync(memory, staging, bytes, cudaMemcpyHostToDevice, nullptr) != cudaSuccess)
        return false;
    if (standard > 0)
        infer<<<dim3(2, 2, standard), 16>>>(memory, models);
    if (standard < count)
        inferHq<<<dim3(2, 2, count - standard), 32>>>(memory + standard, models);
    if (cudaGetLastError() != cudaSuccess ||
        cudaMemcpyAsync(staging, memory, bytes, cudaMemcpyDeviceToHost, nullptr) != cudaSuccess ||
        cudaEventRecord(done, nullptr) != cudaSuccess || cudaEventSynchronize(done) != cudaSuccess)
        return false;
    // A bad value would stay in the recurrent state, also after a return to CPU.
    for (int n = 0; n < count; ++n)
        for (auto& profile : staging[n].state)
            for (auto& channel : profile)
                for (float h : channel)
                    if (!std::isfinite(h))
                        return false;
    for (int n = 0; n < count; ++n)
    {
        std::memcpy(jobs[n]->state, staging[place[n]].state, sizeof(Job::state));
        std::memcpy(jobs[n]->output, staging[place[n]].output, sizeof(Job::output));
    }
    return true;
}

CudaDevice::~CudaDevice()
{
    if (index < 0 || cudaSetDevice(index) != cudaSuccess)
        return;
    if (memory)
        cudaFree(memory);
    if (models)
        cudaFree(models);
    if (staging)
        cudaFreeHost(staging);
    if (done)
        cudaEventDestroy(done);
}
} // namespace nt1
