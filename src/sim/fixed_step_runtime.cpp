// K1007-005 Phase 4: fixed-step simulation runtime implementation.
// See fixed_step_runtime.hpp for the semantics contract.

#include "sim/fixed_step_runtime.hpp"

namespace kepler::sim {

FixedStepRuntime::FixedStepRuntime(IClock& clock, std::uint32_t tick_rate_hz) noexcept
    : clock_(&clock), tick_rate_hz_(tick_rate_hz) {
    if (tick_rate_hz >= kMinTickRateHz && tick_rate_hz <= kMaxTickRateHz) {
        // Exact integer step: 1s expressed in nanoseconds divided by the
        // rate. Rates that do not divide evenly produce a truncated step
        // (documented; the default 20 and all test rates divide evenly).
        stats_.step_duration = std::chrono::nanoseconds(1'000'000'000) / tick_rate_hz;
        step_duration_ = stats_.step_duration;
    }
}

bool FixedStepRuntime::start() noexcept {
    if (state_ != RuntimeState::Initialized) {
        return false;
    }
    if (stats_.step_duration.count() == 0) {
        return false; // constructed with an invalid rate: never startable
    }
    state_ = RuntimeState::Running;
    // The first tick is due one full step after start.
    next_deadline_ = clock_->now() + stats_.step_duration;
    stats_.last_observed_wall = clock_->now();
    return true;
}

bool FixedStepRuntime::stop() noexcept {
    if (state_ == RuntimeState::Stopped || state_ == RuntimeState::Shutdown) {
        return state_ == RuntimeState::Stopped;
    }
    state_ = RuntimeState::Stopped;
    return true;
}

void FixedStepRuntime::shutdown() noexcept { state_ = RuntimeState::Shutdown; }

StepOutcome FixedStepRuntime::step() noexcept {
    if (state_ != RuntimeState::Running) {
        return StepOutcome::Refused; // R-005-16: no ticks outside Running
    }
    const std::chrono::nanoseconds now = clock_->now();
    stats_.last_observed_wall = now;

    if (tick_limit_ != 0 && stats_.tick_count >= tick_limit_) {
        return StepOutcome::Complete;
    }

    std::uint64_t executed = 0;
    while (state_ == RuntimeState::Running && now >= next_deadline_) {
        if (tick_limit_ != 0 && stats_.tick_count >= tick_limit_) {
            break;
        }
        if (executed >= kMaxCatchUpTicksPerStep) {
            // Drift policy: skip the remaining backlog instead of unbounded
            // work; the next deadline moves to "now + one step" so the
            // runtime resumes at the observed pace. skipped_ticks counts
            // the actual discarded ticks (the tick due exactly at `now`
            // runs on the next step() call).
            const std::chrono::nanoseconds backlog = now - next_deadline_;
            if (backlog > std::chrono::nanoseconds::zero()) {
                stats_.skipped_ticks += static_cast<std::uint64_t>(
                    backlog / stats_.step_duration);
            }
            next_deadline_ = now + stats_.step_duration;
            break;
        }
        execute_tick();
        ++executed;
        next_deadline_ += stats_.step_duration;
    }

    if (tick_limit_ != 0 && stats_.tick_count >= tick_limit_) {
        return StepOutcome::Complete;
    }
    return executed > 0 ? StepOutcome::Advanced : StepOutcome::Wait;
}

std::chrono::nanoseconds FixedStepRuntime::time_until_next_tick() const noexcept {
    if (state_ != RuntimeState::Running) {
        return std::chrono::nanoseconds::zero();
    }
    const std::chrono::nanoseconds remaining = next_deadline_ - clock_->now();
    return remaining > std::chrono::nanoseconds::zero() ? remaining
                                                        : std::chrono::nanoseconds::zero();
}

void FixedStepRuntime::execute_tick() noexcept {
    ++stats_.tick_count;
    // Exact simulated time: tick_count * step (R-005-12).
    stats_.simulated_time = stats_.step_duration *
                            static_cast<std::int64_t>(stats_.tick_count);
    for (ISimulationSystem* system : systems_) {
        system->on_tick(stats_.tick_count, stats_.simulated_time);
    }
}

} // namespace kepler::sim
