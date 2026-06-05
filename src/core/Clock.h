#pragma once

#include <chrono>
#include <cstdint>

namespace hpb {

/// Monotonic steady-clock timestamp in nanoseconds. Shared between the capture
/// thread (frame timestamp) and the render path (latency measurement) so they
/// use the same time base.
inline std::int64_t steadyNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace hpb
