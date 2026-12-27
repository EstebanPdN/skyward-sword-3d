#pragma once
#include <cstdint>
namespace render {
// The counters advance on the top LCD refresh, never on submission.
struct Cadence {
    std::uint64_t tick{}, buildUs{}, gpuUs{};
    unsigned shown{}, repeats{}, intermediate{}, over10ms{};
    std::uint64_t waitTicks{};
};
Cadence cadence();
unsigned picturesForStep(unsigned requestedHz);
bool drawingPair();
bool captureBetween(std::uint8_t* rows);
bool awaitLatest();
struct ProjectionCheck { unsigned views{}; float worstRelativeError{}; };
ProjectionCheck projectionCheck(bool reset = false);
}
