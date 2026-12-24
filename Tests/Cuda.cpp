#include "Neural/CudaDevice.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <numeric>

int main()
{
    nt1::Weights<16> w[2];
    nt1::Weights<32> wHq[2];
    int i = 0;
    for (auto path : {"Models/Weights/nt1-48000-3.75.bin", "Models/Weights/nt1-48000-7.5.bin"})
        if (!std::ifstream(path, std::ios::binary).read((char*)&w[i++], sizeof(w[0])))
            return 1;
    i = 0;
    for (auto path : {"Models/Weights/nt1-hq-96000-3.75.bin", "Models/Weights/nt1-hq-96000-7.5.bin"})
        if (!std::ifstream(path, std::ios::binary).read((char*)&wHq[i++], sizeof(wHq[0])))
            return 1;
    nt1::CudaDevice gpu;
    if (!gpu.open(0, w, wHq))
        return 2;
    nt1::Job job{};
    std::array<double, 500> times;
    float worst = 0;
    nt1::Gru<16> refs[2][2];
    for (int n = 0; n < int(times.size()); ++n)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int t = 0; t < nt1::frames; ++t)
                job.input[ch][t] = std::sin(.11f * (1 + ch) * (n * nt1::frames + t));
            for (int p = 0; p < 2; ++p)
                std::copy_n(refs[p][ch].state.begin(), 16, job.state[p][ch]);
        }
        auto start = std::chrono::steady_clock::now();
        if (!gpu.run(job))
            return 3;
        times[n] =
            std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
        for (int p = 0; p < 2; ++p)
            for (int ch = 0; ch < 2; ++ch)
                for (int t = 0; t < nt1::frames; ++t)
                {
                    float y = refs[p][ch].process(w[p], job.input[ch][t]);
                    float err = std::abs(y - job.output[p][ch][t]);
                    if (!std::isfinite(err))
                        return 4;
                    worst = std::max(worst, err);
                }
    }
    float worstHq = 0;
    nt1::Gru<32> refsHq[2][2];
    for (int n = 0; n < 50; ++n)
    {
        job.hq = true;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int t = 0; t < nt1::hqFrames; ++t)
                job.input[ch][t] = std::sin(.07f * (1 + ch) * (n * nt1::hqFrames + t));
            for (int p = 0; p < 2; ++p)
                std::copy_n(refsHq[p][ch].state.begin(), 32, job.stateHq[p][ch]);
        }
        if (!gpu.run(job))
            return 3;
        for (int p = 0; p < 2; ++p)
            for (int ch = 0; ch < 2; ++ch)
                for (int t = 0; t < nt1::hqFrames; ++t)
                {
                    float y = refsHq[p][ch].process(wHq[p], job.input[ch][t]);
                    float err = std::abs(y - job.output[p][ch][t]);
                    if (!std::isfinite(err))
                        return 4;
                    worstHq = std::max(worstHq, err);
                }
    }
    std::sort(times.begin(), times.end());
    std::ofstream out("validation/cuda.csv");
    out << "device,jobs,frames,mean_us,p95_us,p99_us,worst_us,max_error,max_error_hq\n"
        << gpu.name << ",500," << nt1::frames << ',' << std::accumulate(times.begin(), times.end(), 0.) / 500
        << ',' << times[474] << ',' << times[494] << ',' << times.back() << ',' << worst << ',' << worstHq
        << '\n';
    std::cout << gpu.name << " max error STD=" << worst << " HQ=" << worstHq << std::endl;
    return (worst < 5e-5f && worstHq < 5e-5f) ? 0 : 5;
}
