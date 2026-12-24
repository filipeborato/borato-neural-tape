#include "Neural/Gru.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace nt1;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

template <int N> bool check(const fs::path& prefix, std::ostream& out)
{
    Weights<N> weights{};
    float vectors[2][4][2048];
    auto path = prefix.filename().string().starts_with("nt1-")
                    ? fs::path("Models/Weights") / prefix.filename()
                    : prefix;
    if (!std::ifstream(path.string() + ".bin", std::ios::binary).read((char*)&weights, sizeof weights) ||
        !std::ifstream(prefix.string() + ".test", std::ios::binary).read((char*)&vectors, sizeof vectors))
        return false;
    float worst = 0;
    for (int row = 0; row < 4; ++row)
    {
        Gru<N> gru;
        for (int i = 0; i < 2048; ++i)
        {
            const float y = gru.process(weights, vectors[0][row][i]);
            if (!std::isfinite(y))
                return false;
            worst = std::max(worst, std::abs(y - vectors[1][row][i]));
        }
    }
    std::cout << prefix << " max error " << worst << std::endl;
    if (worst >= .00005f)
        return false;

    for (int channels : {1, 2})
        for (int frames : {64, 128, 256, 512, 1024})
        {
            Gru<N> states[2];
            std::vector<double> times;
            float sum = 0;
            for (int b = 0; b < 110; ++b)
            {
                const auto start = Clock::now();
                for (int i = 0; i < frames; ++i)
                    for (int ch = 0; ch < channels; ++ch)
                        sum += states[ch].process(weights, vectors[0][2 + ch][i]);
                if (b >= 10)
                    times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - start).count());
            }
            std::sort(times.begin(), times.end());
            out << prefix.filename() << ',' << N << ',' << worst << ',' << channels << ',' << frames << ','
                << times[49] << ',' << times[94] << ',' << times[98] << ',' << times.back() << ',' << sum
                << '\n';
        }
    return true;
}

int main(int argc, char** argv)
{
    if (argc != 2 && argc != 3)
        return 2;
    std::ofstream out(argc == 3 ? argv[2] : "validation/neural.csv");
    out << "model,width,max_error,channels,frames,p50_us,p95_us,p99_us,worst_us,checksum\n";
    int count = 0;
    for (auto entry : fs::directory_iterator(argv[1]))
    {
        auto name = entry.path();
        if (name.extension() != ".test")
            continue;
        name.replace_extension();
        const auto s = name.filename().string();
        const bool ok = s.find("-128-") != s.npos                                   ? check<128>(name, out)
                        : s.find("-64-") != s.npos                                  ? check<64>(name, out)
                        : (s.find("-32-") != s.npos || s.find("nt1-hq-") != s.npos) ? check<32>(name, out)
                                                                                    : check<16>(name, out);
        if (!ok)
            return 1;
        ++count;
    }
    return count < (argc == 3 ? 24 : 6) || !out ? 1 : 0;
}
