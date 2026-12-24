#pragma once

namespace nt1
{
enum class Family
{
    chow,
    akai
};

constexpr const char* familyId(Family family)
{
    return family == Family::akai ? "akai-4000d" : "virtual-tape";
}

constexpr const char* modelId(Family family, bool hq)
{
    if (family == Family::akai)
        return hq ? "nt1-akai-gru32-hq-v1" : "nt1-akai-gru16-v1";
    return hq ? "nt1-chow-gru32-hq-v1" : "nt1-chow-gru16-v1";
}
} // namespace nt1
