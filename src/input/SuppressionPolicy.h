#pragma once
#include <cstdint>
namespace mp {
// This policy is shared by the hook and portable safety tests.
inline bool shouldSuppressMouse(bool enabled, bool injected, bool foregroundMatches,
                               uint64_t now, uint64_t heartbeat) {
    return enabled && !injected && foregroundMatches && now >= heartbeat && now - heartbeat < 500;
}
}
