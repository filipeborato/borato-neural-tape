#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace nt1
{
// Row-major export. Recurrent matrix is transposed for contiguous accumulation.
template <int N> struct Weights
{
    float input[3 * N], recurrent[N][3 * N];
    float inputBias[3 * N], recurrentBias[3 * N];
    float output[N], bias;
};

template <int N> class Gru
{
public:
    using State = std::array<float, N>;

    float process(const Weights<N>& w, float x) noexcept
    {
        alignas(32) float gates[3 * N];
        std::copy_n(w.recurrentBias, 3 * N, gates);
        for (int j = 0; j < N; ++j)
        {
            const float h = state[j];
#if defined(_M_X64) || defined(__SSE2__)
            static_assert(N % 4 == 0);
            const auto broadcast = _mm_set1_ps(h);
            for (int k = 0; k < 3 * N; k += 4)
            {
                auto w4 = _mm_loadu_ps(&w.recurrent[j][k]);
                auto acc = _mm_load_ps(gates + k);
                _mm_store_ps(gates + k, _mm_add_ps(acc, _mm_mul_ps(broadcast, w4)));
            }
#else
            for (int k = 0; k < 3 * N; ++k)
                gates[k] += h * w.recurrent[j][k];
#endif
        }
        alignas(32) float affine[3 * N];
        for (int k = 0; k < 3 * N; ++k)
            affine[k] = w.inputBias[k] + x * w.input[k];

        // PyTorch gate order r, z, n. Reset acts on the recurrent candidate only.
        for (int i = 0; i < N; ++i)
        {
            const float r = sigmoid(gates[i] + affine[i]);
            const float z = sigmoid(gates[N + i] + affine[N + i]);
            const float n = activation(affine[2 * N + i] + r * gates[2 * N + i]);
            state[i] = n + z * (state[i] - n);
        }
        float y = w.bias;
        for (int i = 0; i < N; ++i)
            y += state[i] * w.output[i];
        return y;
    }

    State state{};

private:
    // Padé on half the argument, then tanh(2x). The clamp bounds the tail error.
    static float activation(float x) noexcept
    {
        const float a = std::clamp(x * .5f, -4.5f, 4.5f);
        const float u = a * a;
        const float p = a * (135135.f + u * (17325.f + u * (378.f + u)));
        const float q = 135135.f + u * (62370.f + u * (3150.f + 28.f * u));
        return (2.f * p * q) / (q * q + p * p);
    }

    static float sigmoid(float x) noexcept { return .5f + .5f * activation(.5f * x); }
};
} // namespace nt1
