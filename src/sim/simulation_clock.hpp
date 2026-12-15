#pragma once

// K1007-005 Phase 4: simulation clock abstraction (approved plan §4).
//
// The deterministic simulation runtime never reads the system clock directly:
// it consumes an injected IClock. Production uses SteadyClock; tests use
// ManualClock to advance time exactly and deterministically (no real-time
// sleeps are required for deterministic correctness — assignment R-005-13).
//
// Pure header: no SDK, no database, no I/O dependencies.

#include <chrono>

namespace kepler::sim {

// Monotonic time source for the fixed-step runtime. Implementations must be
// monotonic; wall-clock semantics are reported separately by the runtime and
// never drive tick scheduling.
class IClock {
public:
    virtual ~IClock() = default;
    virtual std::chrono::nanoseconds now() const noexcept = 0;
};

// Production clock: std::chrono::steady_clock.
class SteadyClock final : public IClock {
public:
    std::chrono::nanoseconds now() const noexcept override {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch());
    }
};

// Deterministic test clock: time only changes when the test says so.
class ManualClock final : public IClock {
public:
    std::chrono::nanoseconds now() const noexcept override { return now_; }

    void set(std::chrono::nanoseconds value) noexcept { now_ = value; }
    void advance(std::chrono::nanoseconds delta) noexcept { now_ += delta; }

private:
    std::chrono::nanoseconds now_{0};
};

} // namespace kepler::sim
