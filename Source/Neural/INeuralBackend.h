#pragma once
#include "../Telemetry.h"

namespace nt1
{
struct Capabilities
{
    bool validRate, tapeSpeed, bias;
    static constexpr bool hq = false;
};

struct INeuralBackend
{
    virtual ~INeuralBackend() = default;
    virtual void prepare(int sampleRate) = 0;
    virtual void reset() noexcept = 0;
    virtual float process(int channel, float input, float speed) noexcept = 0;
    virtual int getLatencySamples() const noexcept = 0;
    virtual Capabilities getCapabilities() const noexcept = 0;
    virtual Backend getStatus() const noexcept = 0;
};
} // namespace nt1
