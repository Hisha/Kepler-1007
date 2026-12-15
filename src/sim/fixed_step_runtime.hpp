#pragma once

// K1007-005 Phase 4: deterministic fixed-step simulation runtime
// (approved plan §4, assignment R-005-11..16).
//
// Semantics:
//   - the step duration is exactly 1s / tick_rate_hz; simulated time after
//     k ticks is exactly k * step (integer nanoseconds — no floating-point
//     accumulation, R-005-12);
//   - wall-clock time is observed only through the injected IClock and is
//     reported separately; it never changes tick scheduling;
//   - ticks occur only while the runtime is Running; after stop() or
//     shutdown() no further ticks are processed (R-005-16);
//   - bounded execution mode (set_tick_limit) completes deterministically
//     after N ticks for acceptance runs and tests (R-005-14);
//   - step() executes all due ticks with a bounded catch-up cap; when the
//     runtime is still behind after the cap, the deadline is fast-forwarded
//     to the observed time and skipped_ticks records the drift (production
//     drift policy; ManualClock-driven tests are unaffected);
//   - ISimulationSystem is the extension point for future orbital mechanics,
//     pausing and time acceleration; this assignment registers no systems
//     and implements no physics (R-005-15).
//
// Pure header/translation unit: no SDK, no database, no threads.

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "sim/simulation_clock.hpp"

namespace kepler::sim {

// Accepted tick-rate bounds (assignment default 20 Hz = 50 ms step).
inline constexpr std::uint32_t kMinTickRateHz = 1;
inline constexpr std::uint32_t kMaxTickRateHz = 1000;
inline constexpr std::uint32_t kDefaultTickRateHz = 20;

// Maximum ticks executed per step() call before the drift policy engages.
inline constexpr std::uint64_t kMaxCatchUpTicksPerStep = 256;

// Future extension point: a world system advanced once per tick. Pausing
// maps to stop()/start(); time acceleration maps to a configured rate
// change; orbital mechanics will be implemented as systems in a future
// assignment. Nothing here is implemented in K1007-005 (R-005-15).
class ISimulationSystem {
public:
    virtual ~ISimulationSystem() = default;
    virtual void on_tick(std::uint64_t tick_index,
                         std::chrono::nanoseconds simulated_time) = 0;
};

enum class RuntimeState { Initialized, Running, Stopped, Shutdown };

enum class StepOutcome {
    Advanced,   // at least one tick executed; more may be due
    Wait,       // nothing due; caller may wait until next deadline
    Complete,   // bounded tick limit reached; no further ticks will run
    Refused,    // runtime is not Running (stopped/shutdown): no ticks (R-005-16)
};

struct RuntimeStats final {
    std::uint64_t tick_count{0};
    std::chrono::nanoseconds simulated_time{0}; // exactly tick_count * step
    std::chrono::nanoseconds step_duration{0};
    std::uint64_t skipped_ticks{0}; // drift-policy skips
    std::optional<std::chrono::nanoseconds> last_observed_wall{std::nullopt};
};

class FixedStepRuntime final {
public:
    // Returns false when tick_rate_hz is outside [kMinTickRateHz,
    // kMaxTickRateHz] (R-005-11/R-005-18).
    FixedStepRuntime(IClock& clock, std::uint32_t tick_rate_hz) noexcept;

    // Lifecycle (R-005-14). start(): Initialized -> Running. stop():
    // Running/Initialized -> Stopped (idempotent). shutdown(): any ->
    // Shutdown (permanent; idempotent). None of them throws.
    bool start() noexcept;
    bool stop() noexcept;
    void shutdown() noexcept;

    [[nodiscard]] RuntimeState state() const noexcept { return state_; }
    [[nodiscard]] std::uint32_t tick_rate_hz() const noexcept {
        return tick_rate_hz_;
    }
    [[nodiscard]] std::chrono::nanoseconds step_duration() const noexcept {
        return step_duration_;
    }

    // Bounded execution mode: after tick_limit ticks step() reports
    // Complete (R-005-14). limit of 0 disables bounded mode.
    void set_tick_limit(std::uint64_t tick_limit) noexcept {
        tick_limit_ = tick_limit;
    }
    [[nodiscard]] std::uint64_t tick_limit() const noexcept {
        return tick_limit_;
    }

    // Registers a world system; only meaningful while Initialized (the
    // application registers systems before start()).
    void add_system(ISimulationSystem* system) noexcept {
        systems_.push_back(system);
    }

    // Advances the simulation to the injected clock's current time:
    // executes every due tick (bounded by kMaxCatchUpTicksPerStep), applies
    // the drift policy when still behind, and honours the bounded limit.
    // Returns Refused when the runtime is not Running — no ticks are
    // processed after stop/shutdown (R-005-16).
    StepOutcome step() noexcept;

    // Time the caller may wait without missing the next tick deadline
    // (nanoseconds; 0 when a tick is due or the runtime is not Running).
    [[nodiscard]] std::chrono::nanoseconds time_until_next_tick() const noexcept;

    [[nodiscard]] const RuntimeStats& stats() const noexcept { return stats_; }

    [[nodiscard]] std::uint64_t tick_count() const noexcept {
        return stats_.tick_count;
    }
    [[nodiscard]] std::chrono::nanoseconds simulated_time() const noexcept {
        return stats_.simulated_time;
    }

private:
    void execute_tick() noexcept;

    IClock* clock_;
    std::uint32_t tick_rate_hz_;
    std::chrono::nanoseconds step_duration_{0};
    RuntimeState state_{RuntimeState::Initialized};
    std::uint64_t tick_limit_{0};
    std::chrono::nanoseconds next_deadline_{0};
    std::vector<ISimulationSystem*> systems_;
    RuntimeStats stats_;
};

} // namespace kepler::sim
