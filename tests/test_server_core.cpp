// K1007-005 Phase 5/6: deterministic server-core validation test
// (approved plan §7, assignment R-005-17..19).
//
// Coverage, all database-free, network-free, environment-free and
// fully deterministic:
//   SIM-*   fixed-step runtime semantics with ManualClock (exact step,
//           exact simulated time, wall/sim separation, lifecycle gating,
//           bounded completion, drift policy, invalid rates);
//   UNI-*   universe loader over a fake query source (happy path with
//           NULLs, lookups, orphan/duplicate/unknown-type rejection,
//           empty-table rejection, counts);
//   START-* startup validation (identity mismatch, missing/misnamed
//           migration, uninitialized catalog, happy path);
//   CFG-*   typed configuration (defaults, required keys, range
//           constraints, cross-validator, unknown keys, --set override
//           precedence and provenance, file handling).
//
// No assert(): every check is an explicit result inspection that stays
// active in Release. main() returns non-zero on the first failure batch.

#include <hisha/runtime/config/Configuration.hpp>

#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "server/db_startup.hpp"
#include "server/query_source.hpp"
#include "server/server_config.hpp"
#include "server/universe_loader.hpp"
#include "sim/fixed_step_runtime.hpp"
#include "sim/simulation_clock.hpp"

namespace {

// ── check plumbing ────────────────────────────────────────────────────────
int g_failures = 0;
int g_checks = 0;

void check(bool condition, std::string_view what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

void check_eq(std::uint64_t actual, std::uint64_t expected,
              std::string_view what) {
    ++g_checks;
    if (actual != expected) {
        ++g_failures;
        std::cerr << "FAIL: " << what << " (actual=" << actual
                  << ", expected=" << expected << ")\n";
    }
}

// ── fixture values ────────────────────────────────────────────────────────
kepler::server::QueryValue int_val(std::int64_t value) {
    kepler::server::QueryValue v;
    v.kind = kepler::server::QueryValue::Kind::Integer;
    v.integer = value;
    return v;
}

kepler::server::QueryValue dbl(double value) {
    kepler::server::QueryValue v;
    v.kind = kepler::server::QueryValue::Kind::Double;
    v.number = value;
    return v;
}

kepler::server::QueryValue txt(std::string value) {
    kepler::server::QueryValue v;
    v.kind = kepler::server::QueryValue::Kind::Text;
    v.text = std::move(value);
    return v;
}

kepler::server::QueryValue nul() { return kepler::server::QueryValue{}; }

// ── fake query source ─────────────────────────────────────────────────────
// Deterministic scripted source: each expectation matches the first
// unconsumed issued statement containing `contains`.
class FakeQuerySource final : public kepler::server::IQuerySource {
public:
    struct Expectation final {
        std::string contains;
        std::vector<kepler::server::QueryRow> rows;
        bool ok{true};
        std::string error;
        bool consumed{false};
    };

    void expect(std::string contains,
                std::vector<kepler::server::QueryRow> rows) {
        expectations_.push_back(
            {std::move(contains), std::move(rows), true, {}, false});
    }
    void expect_failure(std::string contains, std::string error) {
        expectations_.push_back(
            {std::move(contains), {}, false, std::move(error), false});
    }

    bool query(std::string_view sql,
               std::vector<kepler::server::QueryRow>& rows_out,
               std::string& error_out) noexcept override {
        issued_.emplace_back(sql);
        for (Expectation& expectation : expectations_) {
            if (expectation.consumed) {
                continue;
            }
            if (std::string(sql).find(expectation.contains) != std::string::npos) {
                expectation.consumed = true;
                rows_out = expectation.rows;
                error_out = expectation.error;
                return expectation.ok;
            }
        }
        rows_out.clear();
        error_out = "fake: unexpected statement: " + std::string(sql);
        return false;
    }

    [[nodiscard]] const std::vector<std::string>& issued() const noexcept {
        return issued_;
    }
    [[nodiscard]] bool all_consumed() const noexcept {
        for (const Expectation& expectation : expectations_) {
            if (!expectation.consumed) {
                return false;
            }
        }
        return true;
    }

    std::vector<Expectation> expectations_;

private:
    std::vector<std::string> issued_;
};

} // namespace

int main() {
    // ═══ SIM: fixed-step runtime ══════════════════════════════════════════
    {
        kepler::sim::ManualClock clock;
        kepler::sim::FixedStepRuntime runtime(clock, 20);
        check_eq(static_cast<std::uint64_t>(
                     std::chrono::duration_cast<std::chrono::milliseconds>(
                         runtime.step_duration())
                         .count()),
                 50, "SIM-default-20hz-step-is-50ms");
        check(runtime.start(), "SIM-start");
        check(runtime.state() == kepler::sim::RuntimeState::Running,
              "SIM-state-running");

        // No ticks before the first deadline.
        clock.advance(std::chrono::milliseconds(49));
        check(runtime.step() == kepler::sim::StepOutcome::Wait,
              "SIM-before-first-deadline-waits");
        check_eq(runtime.tick_count(), 0, "SIM-no-tick-yet");

        // First tick at exactly 50 ms; simulated time is exact.
        clock.advance(std::chrono::milliseconds(1));
        check(runtime.step() == kepler::sim::StepOutcome::Advanced,
              "SIM-first-tick-advanced");
        check_eq(runtime.tick_count(), 1, "SIM-tick-count-1");
        check_eq(static_cast<std::uint64_t>(
                     std::chrono::duration_cast<std::chrono::nanoseconds>(
                         runtime.simulated_time())
                         .count()),
                 50'000'000, "SIM-simulated-time-exact-1-tick");

        // Wall time and simulated time stay distinct (R-005-12): start the
        // clock far from zero and run 10 more ticks.
        kepler::sim::ManualClock wall_clock;
        wall_clock.set(std::chrono::seconds(100));
        kepler::sim::FixedStepRuntime wall_runtime(wall_clock, 20);
        check(wall_runtime.start(), "SIM-wall-start");
        wall_clock.advance(std::chrono::milliseconds(500));
        wall_runtime.step();
        check_eq(wall_runtime.tick_count(), 10, "SIM-wall-10-ticks");
        check_eq(static_cast<std::uint64_t>(
                     std::chrono::duration_cast<std::chrono::nanoseconds>(
                         wall_runtime.simulated_time())
                         .count()),
                 500'000'000, "SIM-wall-sim-time-500ms-exact");
        check(wall_runtime.stats().last_observed_wall.has_value() &&
                  *wall_runtime.stats().last_observed_wall >=
                      std::chrono::seconds(100),
              "SIM-wall-wall-time-observed-separately");

        // 20 ticks at 20 Hz = exactly 1 s of simulated time.
        kepler::sim::ManualClock exact_clock;
        kepler::sim::FixedStepRuntime exact_runtime(exact_clock, 20);
        check(exact_runtime.start(), "SIM-exact-start");
        exact_clock.advance(std::chrono::milliseconds(1000));
        exact_runtime.step();
        check_eq(exact_runtime.tick_count(), 20, "SIM-exact-20-ticks");
        check_eq(static_cast<std::uint64_t>(
                     std::chrono::duration_cast<std::chrono::nanoseconds>(
                         exact_runtime.simulated_time())
                         .count()),
                 1'000'000'000, "SIM-exact-1s");

        // Configurable rate: 10 Hz -> 100 ms steps.
        kepler::sim::ManualClock rate_clock;
        kepler::sim::FixedStepRuntime rate_runtime(rate_clock, 10);
        check_eq(static_cast<std::uint64_t>(
                     std::chrono::duration_cast<std::chrono::milliseconds>(
                         rate_runtime.step_duration())
                         .count()),
                 100, "SIM-10hz-step-100ms");
        check(rate_runtime.start(), "SIM-10hz-start");
        rate_clock.advance(std::chrono::milliseconds(350));
        rate_runtime.step();
        check_eq(rate_runtime.tick_count(), 3, "SIM-10hz-3-ticks-in-350ms");
    }

    // Invalid rates are rejected (never startable).
    {
        kepler::sim::ManualClock clock;
        kepler::sim::FixedStepRuntime zero(clock, 0);
        check(!zero.start(), "SIM-invalid-rate-0-not-startable");
        check(zero.state() == kepler::sim::RuntimeState::Initialized,
              "SIM-invalid-rate-0-state");
        kepler::sim::FixedStepRuntime huge(clock, 1001);
        check(!huge.start(), "SIM-invalid-rate-1001-not-startable");
    }

    // Lifecycle gating: no ticks after stop or shutdown (R-005-16).
    {
        kepler::sim::ManualClock clock;
        kepler::sim::FixedStepRuntime runtime(clock, 20);
        check(runtime.start(), "SIM-gate-start");
        check(runtime.stop(), "SIM-gate-stop");
        clock.advance(std::chrono::seconds(1));
        check(runtime.step() == kepler::sim::StepOutcome::Refused,
              "SIM-stopped-refuses-ticks");
        check_eq(runtime.tick_count(), 0, "SIM-stopped-no-ticks");
        runtime.shutdown();
        check(runtime.state() == kepler::sim::RuntimeState::Shutdown,
              "SIM-shutdown-state");
        check(runtime.step() == kepler::sim::StepOutcome::Refused,
              "SIM-shutdown-refuses-ticks");
        check(!runtime.start(), "SIM-shutdown-not-restartable");
    }

    // Bounded execution mode (R-005-14).
    {
        kepler::sim::ManualClock clock;
        kepler::sim::FixedStepRuntime runtime(clock, 20);
        runtime.set_tick_limit(5);
        check(runtime.start(), "SIM-bounded-start");
        clock.advance(std::chrono::seconds(10)); // far beyond 5 ticks
        check(runtime.step() == kepler::sim::StepOutcome::Complete,
              "SIM-bounded-completes");
        check_eq(runtime.tick_count(), 5, "SIM-bounded-exactly-5-ticks");
        check(runtime.step() == kepler::sim::StepOutcome::Complete,
              "SIM-bounded-stays-complete");
        check_eq(runtime.tick_count(), 5, "SIM-bounded-no-extra-ticks");
    }

    // Drift policy: bounded catch-up, backlog counted, resume at observed
    // pace.
    {
        kepler::sim::ManualClock clock;
        kepler::sim::FixedStepRuntime runtime(clock, 20);
        check(runtime.start(), "SIM-drift-start");
        clock.advance(std::chrono::nanoseconds(
            300LL * 50'000'000LL)); // 300 steps behind in one call
        check(runtime.step() == kepler::sim::StepOutcome::Advanced,
              "SIM-drift-advanced");
        check_eq(runtime.tick_count(),
                 kepler::sim::kMaxCatchUpTicksPerStep,
                 "SIM-drift-catch-up-capped");
        check(runtime.stats().skipped_ticks > 0, "SIM-drift-backlog-counted");
        check_eq(runtime.tick_count() + runtime.stats().skipped_ticks, 299,
                 "SIM-drift-tick-plus-skip-accounting");
        // Resumes at the observed pace: one more step's wait, then one tick.
        check(runtime.step() == kepler::sim::StepOutcome::Wait,
              "SIM-drift-resumes-waiting");
        clock.advance(std::chrono::milliseconds(50));
        check(runtime.step() == kepler::sim::StepOutcome::Advanced,
              "SIM-drift-resumes-ticking");
    }

    // time_until_next_tick is bounded and never negative.
    {
        kepler::sim::ManualClock clock;
        kepler::sim::FixedStepRuntime runtime(clock, 20);
        check(runtime.start(), "SIM-wait-start");
        clock.advance(std::chrono::milliseconds(20));
        auto until = runtime.time_until_next_tick();
        check(until > std::chrono::nanoseconds::zero() &&
                  until <= std::chrono::milliseconds(50),
              "SIM-time-until-next-tick-bounded");
    }

    // ═══ UNI: universe loader over a fake source ═══════════════════════════
    auto make_universe_source = []() {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect(
            "FROM body_types",
            {std::vector<kepler::server::QueryRow>{
                 {txt("asteroid_field")}, {txt("barycenter")}, {txt("moon")},
                 {txt("planet")},         {txt("star")}}});
        // systems: id, designation, display_name, is_origin,
        //          position_quality, x, y, z
        source->expect(
            "FROM systems",
            {kepler::server::QueryRow{int_val(295), txt("Kepler-1007"),
                                      txt("Kepler-1007"), int_val(0),
                                      txt("estimated"), dbl(100.0), dbl(200.0),
                                      dbl(300.0)},
             kepler::server::QueryRow{int_val(1), txt("Origin-System"), nul(),
                                      int_val(1), txt("exact"), dbl(0.0),
                                      dbl(0.0), dbl(0.0)}});
        // bodies: id, system, type, local_desig, display, mass, mass_q,
        //         radius, radius_q  (988 = star of system 1; 989 = planet)
        source->expect(
            "FROM celestial_bodies",
            {kepler::server::QueryRow{int_val(988), int_val(1), txt("star"),
                                      nul(), nul(), dbl(2.0e30),
                                      txt("estimated"), dbl(6.9e8),
                                      txt("estimated")},
             kepler::server::QueryRow{int_val(989), int_val(295), txt("planet"),
                                      nul(), txt("Kepler-1007 b"), nul(),
                                      txt("unknown"), nul(), txt("unknown")}});
        // orbits: empty before activation (K1007-012 live baseline); the
        // loader tolerates zero active orbits.
        source->expect("FROM orbits", {});
        return source;
    };

    {
        auto source = make_universe_source();
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(*source, universe);
        check(report.success, "UNI-happy-path");
        if (report.success) {
            check_eq(report.counts.systems, 2, "UNI-count-systems");
            check_eq(report.counts.bodies, 2, "UNI-count-bodies");
            check_eq(report.counts.stars, 1, "UNI-count-stars");
            check_eq(report.counts.planets, 1, "UNI-count-planets");
            check_eq(report.counts.orbits, 0, "UNI-count-orbits-zero");

            const auto* kepler =
                universe.find_system_by_designation("Kepler-1007");
            check(kepler != nullptr && kepler->system_id == 295,
                  "UNI-kepler1007-lookup-by-designation");
            check(kepler != nullptr && kepler->position_x_m.has_value() &&
                      *kepler->position_x_m == 100.0,
                  "UNI-system-position-loaded");
            const auto* origin = universe.find_system(1);
            check(origin != nullptr && origin->is_origin,
                  "UNI-origin-flag-loaded");
            check(origin != nullptr && !origin->display_name.has_value(),
                  "UNI-null-display-name-stays-absent");

            const auto planet_b =
                universe.find_bodies_by_display_name("Kepler-1007 b");
            check(planet_b.size() == 1 && planet_b.front()->body_id == 989,
                  "UNI-kepler1007-b-lookup-by-display-name");
            check(planet_b.size() == 1 && !planet_b.front()->mass_kg.has_value(),
                  "UNI-null-mass-never-coerced-to-zero");
            check(planet_b.size() == 1 &&
                      planet_b.front()->mass_quality == "unknown",
                  "UNI-null-mass-quality-preserved");
            check(planet_b.size() == 1 &&
                      !planet_b.front()->radius_m.has_value(),
                  "UNI-null-radius-stays-absent");

            const auto* star = universe.find_body(988);
            check(star != nullptr && star->system_id == 1,
                  "UNI-star-system-relationship");
            check(star != nullptr && star->mass_kg.has_value() &&
                      star->mass_quality == "estimated",
                  "UNI-estimated-value-with-quality");
            check(universe.bodies_of_system(295).size() == 1,
                  "UNI-bodies-of-system-index");
        }
        check(source->all_consumed(), "UNI-happy-path-all-queries-issued");
        // SELECT-only contract: every issued statement is a SELECT (R-005-10).
        for (const std::string& sql : source->issued()) {
            check(sql.rfind("SELECT", 0) == 0, "UNI-only-select-statements");
        }
    }

    // Orphan body rejected with an actionable error (R-005-08).
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("FROM body_types",
                       {std::vector<kepler::server::QueryRow>{{txt("star")}}});
        source->expect("FROM systems",
                       {kepler::server::QueryRow{int_val(1), txt("Sys"), nul(),
                                                 int_val(1), txt("exact"),
                                                 dbl(0.0), dbl(0.0),
                                                 dbl(0.0)}});
        source->expect(
            "FROM celestial_bodies",
            {kepler::server::QueryRow{int_val(7), int_val(42), txt("star"),
                                      nul(), nul(), dbl(1.0), txt("measured"),
                                      dbl(1.0), txt("measured")}});
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(*source, universe);
        check(!report.success, "UNI-orphan-body-rejected");
        check(report.error.find("body 7") != std::string::npos &&
                  report.error.find("unknown system 42") != std::string::npos,
              "UNI-orphan-body-actionable-error");
    }

    // Duplicate system designation rejected.
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("FROM body_types",
                       {std::vector<kepler::server::QueryRow>{{txt("star")}}});
        source->expect(
            "FROM systems",
            {kepler::server::QueryRow{int_val(1), txt("Dup"), nul(),
                                      int_val(1), txt("exact"), dbl(0.0),
                                      dbl(0.0), dbl(0.0)},
             kepler::server::QueryRow{int_val(2), txt("Dup"), nul(),
                                      int_val(0), txt("exact"), dbl(0.0),
                                      dbl(0.0), dbl(0.0)}});
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(*source, universe);
        check(!report.success, "UNI-duplicate-designation-rejected");
        check(report.error.find("duplicate") != std::string::npos,
              "UNI-duplicate-actionable-error");
    }

    // Unknown type_key rejected.
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("FROM body_types",
                       {std::vector<kepler::server::QueryRow>{{txt("star")}}});
        source->expect("FROM systems",
                       {kepler::server::QueryRow{int_val(1), txt("Sys"), nul(),
                                                 int_val(1), txt("exact"),
                                                 dbl(0.0), dbl(0.0),
                                                 dbl(0.0)}});
        source->expect(
            "FROM celestial_bodies",
            {kepler::server::QueryRow{int_val(5), int_val(1), txt("rock"),
                                      nul(), nul(), dbl(1.0), txt("measured"),
                                      dbl(1.0), txt("measured")}});
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(*source, universe);
        check(!report.success, "UNI-unknown-type-rejected");
        check(report.error.find("body 5") != std::string::npos,
              "UNI-unknown-type-names-body");
    }

    // Empty systems table rejected (uninitialized catalog).
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("FROM body_types",
                       {std::vector<kepler::server::QueryRow>{{txt("star")}}});
        source->expect("FROM systems", {});
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(*source, universe);
        check(!report.success, "UNI-empty-systems-rejected");
        check(report.error.find("kepler1007-catalog") != std::string::npos,
              "UNI-empty-systems-actionable-error");
    }

    // Query failure propagates as an actionable error.
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("FROM body_types",
                       {std::vector<kepler::server::QueryRow>{{txt("star")}}});
        source->expect_failure("FROM systems", "connection lost");
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(*source, universe);
        check(!report.success, "UNI-query-failure-rejected");
        check(report.error.find("connection lost") != std::string::npos,
              "UNI-query-failure-propagated");
    }

    // Production bounded-working-set path: every large table query carries
    // the boundary derived from the last loaded system id.
    {
        FakeQuerySource source;
        source.expect("FROM body_types", {{txt("star")}});
        source.expect("FROM systems",
                      {{int_val(1), txt("Kepler-1007"), nul(), int_val(1),
                        txt("exact"), dbl(0.0), dbl(0.0), dbl(0.0)}});
        source.expect("FROM celestial_bodies",
                      {{int_val(1), int_val(1), txt("star"), nul(), nul(),
                        nul(), txt("unknown"), nul(), txt("unknown")}});
        source.expect("FROM orbits", {});
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(
            source, universe, kepler::server::UniverseLoadOptions{1});
        check(report.success && report.counts.systems == 1,
              "UNI-bounded-working-set-loads");
        const auto& issued = source.issued();
        check(issued.size() == 4 && issued[1].find("LIMIT 1") != std::string::npos,
              "UNI-bounded-systems-query");
        check(issued.size() == 4 &&
                  issued[2].find("WHERE system_id <= 1") != std::string::npos,
              "UNI-bounded-bodies-query");
        check(issued.size() == 4 &&
                  issued[3].find("WHERE ob.system_id <= 1") != std::string::npos,
              "UNI-bounded-orbits-query");
    }

    // ═══ START: startup validation ═════════════════════════════════════════
    auto make_startup_source = []() {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("SELECT DATABASE()",
                       {std::vector<kepler::server::QueryRow>{{txt("kepler1007")}}});
        source->expect(
            "FROM schema_migrations",
            {kepler::server::QueryRow{int_val(1), txt("foundation")},
             kepler::server::QueryRow{int_val(2), txt("bodies_and_orbits_core")},
             kepler::server::QueryRow{int_val(3), txt("provenance_and_clock")}});
        source->expect("COUNT(*) FROM systems",
                       {std::vector<kepler::server::QueryRow>{{int_val(101)}}});
        source->expect("FROM catalog_sources",
                       {std::vector<kepler::server::QueryRow>{{int_val(1)}}});
        // Live K1007-004 data: no origin system designated (is_origin = 0
        // everywhere); the server reports this, it does not require it.
        source->expect("is_origin = 1",
                       {std::vector<kepler::server::QueryRow>{{int_val(0)}}});
        source->expect("type_key = 'star'",
                       {std::vector<kepler::server::QueryRow>{{int_val(101)}}});
        return source;
    };

    {
        auto source = make_startup_source();
        const auto report =
            kepler::server::verify_startup_state(*source, "kepler1007");
        check(report.success, "START-happy-path");
        check(report.connected_database == "kepler1007",
              "START-identity-reported");
        check_eq(report.systems, 101, "START-systems-count-reported");
        check_eq(report.stars, 101, "START-stars-count-reported");
        check_eq(report.origin_systems, 0,
                 "START-no-origin-designation-accepted");
        check(report.error.empty(), "START-happy-path-no-error");
        for (const std::string& sql : source->issued()) {
            check(sql.rfind("SELECT", 0) == 0, "START-only-select-statements");
        }
    }

    // Identity mismatch rejected.
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("SELECT DATABASE()",
                       {std::vector<kepler::server::QueryRow>{{txt("other")}}});
        const auto report =
            kepler::server::verify_startup_state(*source, "kepler1007");
        check(!report.success, "START-identity-mismatch-rejected");
        check(report.error.find("does not match") != std::string::npos,
              "START-identity-mismatch-actionable");
    }

    // Missing migration rejected with the migration-tool instruction.
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("SELECT DATABASE()",
                       {std::vector<kepler::server::QueryRow>{{txt("kepler1007")}}});
        source->expect(
            "FROM schema_migrations",
            {kepler::server::QueryRow{int_val(1), txt("foundation")},
             kepler::server::QueryRow{int_val(3), txt("provenance_and_clock")}});
        const auto report =
            kepler::server::verify_startup_state(*source, "kepler1007");
        check(!report.success, "START-missing-migration-rejected");
        check(report.error.find("kepler1007-schema-migrate") !=
                  std::string::npos,
              "START-missing-migration-actionable");
        check(report.error.find("V2") != std::string::npos,
              "START-missing-migration-names-version");
    }

    // Misnamed migration rejected (history inconsistent).
    {
        auto source = std::make_unique<FakeQuerySource>();
        source->expect("SELECT DATABASE()",
                       {std::vector<kepler::server::QueryRow>{{txt("kepler1007")}}});
        source->expect(
            "FROM schema_migrations",
            {kepler::server::QueryRow{int_val(1), txt("wrong_name")},
             kepler::server::QueryRow{int_val(2), txt("bodies_and_orbits_core")},
             kepler::server::QueryRow{int_val(3), txt("provenance_and_clock")}});
        const auto report =
            kepler::server::verify_startup_state(*source, "kepler1007");
        check(!report.success, "START-misnamed-migration-rejected");
        check(report.error.find("inconsistent") != std::string::npos,
              "START-misnamed-migration-actionable");
    }

    // More than one origin system rejected (schema allows at most one).
    {
        auto source = make_startup_source();
        source->expectations_[4].rows[0][0] = int_val(2); // origin count
        const auto report =
            kepler::server::verify_startup_state(*source, "kepler1007");
        check(!report.success, "START-two-origins-rejected");
        check(report.error.find("at most one") != std::string::npos,
              "START-two-origins-actionable");
    }

    // Uninitialized catalog (no systems) rejected.
    {
        auto source = make_startup_source();
        source->expectations_[2].rows[0][0] = int_val(0); // systems count
        const auto report =
            kepler::server::verify_startup_state(*source, "kepler1007");
        check(!report.success, "START-uninitialized-catalog-rejected");
        check(report.error.find("not initialized") != std::string::npos,
              "START-uninitialized-catalog-actionable");
    }

    // ═══ CFG: typed configuration ══════════════════════════════════════════
    using namespace hisha::runtime::config;

    auto load_from = [](const std::filesystem::path* file,
                        std::vector<std::string>* overrides) {
        Schema schema;
        if (auto status = kepler::server::build_server_config_schema(schema);
            !status) {
            return LoadResult{};
        }
        LoadRequest request;
        request.file = file == nullptr ? std::nullopt
                                       : std::optional<std::filesystem::path>{*file};
        std::vector<Override> override_values;
        if (overrides != nullptr) {
            override_values.reserve(overrides->size());
            for (std::size_t i = 0; i < overrides->size(); ++i) {
                override_values.push_back({(*overrides)[i], i + 1});
            }
        }
        request.command_line_overrides = override_values;
        return load_and_validate(schema, request);
    };

    const auto temp_file =
        std::filesystem::temp_directory_path() /
        ("kepler1007-server-test-" + std::to_string(
                                         static_cast<unsigned long>(
                                             ::getpid())) +
         ".conf");
    struct TempFileGuard final {
        std::filesystem::path path;
        ~TempFileGuard() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } guard{temp_file};

    auto write_conf = [&](std::string_view body) {
        std::ofstream out(temp_file, std::ios::trunc);
        out << body;
    };

    // Defaults: only required keys supplied.
    {
        write_conf("database.name=kepler1007\ndatabase.user=kepler_server\n"
                   "database.ca_file=/tmp/ca.pem\n");
        const auto result = load_from(&temp_file, nullptr);
        check(static_cast<bool>(result), "CFG-valid-file-loads");
        if (result) {
            kepler::server::ServerSettings settings;
            std::string error;
            check(kepler::server::extract_server_settings(
                      *result.configuration, settings, error),
                  "CFG-extract-succeeds");
            check(settings.database_host == "127.0.0.1", "CFG-default-host");
            check_eq(settings.database_port, 3306, "CFG-default-port");
            check_eq(settings.tick_rate_hz, 20, "CFG-default-tick-rate");
            check_eq(settings.max_loaded_systems, 256,
                     "CFG-default-max-loaded-systems");
            check(settings.credential_environment == "KEPLER_DB_PASSWORD",
                  "CFG-default-credential-env");
            check(!settings.bounded_ticks.has_value(),
                  "CFG-bounded-ticks-absent-by-default");
            check(result.configuration->source("database.host") != nullptr &&
                      result.configuration->source("database.host")->kind ==
                          SourceKind::Default,
                  "CFG-default-provenance");
        }
    }

    // Missing required keys rejected before any I/O.
    {
        write_conf("# empty configuration\n");
        const auto result = load_from(&temp_file, nullptr);
        check(!result, "CFG-missing-required-rejected");
        std::size_t missing = 0;
        for (const auto& diagnostic : result.diagnostics) {
            if (diagnostic.code == ErrorCode::MissingRequired) {
                ++missing;
            }
        }
        check_eq(missing, 3, "CFG-three-required-missing-diagnostics");
    }

    // Invalid tick rates rejected (0 and 1001).
    {
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "simulation.tick_rate_hz=0\n");
        check(!load_from(&temp_file, nullptr), "CFG-tick-rate-0-rejected");
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "simulation.tick_rate_hz=1001\n");
        check(!load_from(&temp_file, nullptr), "CFG-tick-rate-1001-rejected");
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "simulation.tick_rate_hz=60\n");
        check(static_cast<bool>(load_from(&temp_file, nullptr)),
              "CFG-tick-rate-60-accepted");
    }

    // Bounded working-set configuration is independently validated.
    {
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "universe.max_loaded_systems=0\n");
        check(!load_from(&temp_file, nullptr),
              "CFG-max-loaded-systems-0-rejected");
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "universe.max_loaded_systems=100000\n");
        check(static_cast<bool>(load_from(&temp_file, nullptr)),
              "CFG-max-loaded-systems-100000-accepted");
    }

    // Wrong database name rejected by the cross-validator.
    {
        write_conf("database.name=production\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n");
        const auto result = load_from(&temp_file, nullptr);
        check(!result, "CFG-wrong-database-name-rejected");
        check(!result.diagnostics.empty() &&
                  result.diagnostics.front().key == "database.name",
              "CFG-wrong-database-name-diagnostic-key");
    }

    // Invalid port rejected.
    {
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\ndatabase.port=70000\n");
        check(!load_from(&temp_file, nullptr), "CFG-invalid-port-rejected");
    }

    // bounded_ticks = 0 rejected; >= 1 accepted.
    {
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "simulation.bounded_ticks=0\n");
        check(!load_from(&temp_file, nullptr), "CFG-bounded-ticks-0-rejected");
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "simulation.bounded_ticks=100\n");
        const auto result = load_from(&temp_file, nullptr);
        check(static_cast<bool>(result), "CFG-bounded-ticks-100-accepted");
        if (result) {
            kepler::server::ServerSettings settings;
            std::string error;
            check(kepler::server::extract_server_settings(
                      *result.configuration, settings, error) &&
                      settings.bounded_ticks.has_value() &&
                      *settings.bounded_ticks == 100,
                  "CFG-bounded-ticks-extracted");
        }
    }

    // Unknown keys rejected (file and --set).
    {
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\nbogus.key=1\n");
        check(!load_from(&temp_file, nullptr), "CFG-unknown-file-key-rejected");
        std::vector<std::string> overrides{"bogus.key=1"};
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n");
        check(!load_from(&temp_file, &overrides), "CFG-unknown-set-key-rejected");
    }

    // --set overrides win over the file, with command-line provenance.
    {
        write_conf("database.name=kepler1007\ndatabase.user=file-user\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "database.host=file-host\n");
        std::vector<std::string> overrides{"database.host=cli-host",
                                           "database.user=cli-user"};
        const auto result = load_from(&temp_file, &overrides);
        check(static_cast<bool>(result), "CFG-overrides-load");
        if (result) {
            kepler::server::ServerSettings settings;
            std::string error;
            check(kepler::server::extract_server_settings(
                      *result.configuration, settings, error),
                  "CFG-overrides-extract");
            check(settings.database_host == "cli-host",
                  "CFG-set-overrides-file-host");
            check(settings.database_user == "cli-user",
                  "CFG-set-overrides-file-user");
            check(result.configuration->source("database.host") != nullptr &&
                      result.configuration->source("database.host")->kind ==
                          SourceKind::CommandLine,
                  "CFG-command-line-provenance");
        }
    }

    // Missing configuration file rejected.
    {
        const std::filesystem::path missing =
            temp_file.parent_path() / "definitely-missing-kepler.conf";
        check(!load_from(&missing, nullptr), "CFG-missing-file-rejected");
    }

    // Sensitive-value redaction contract: no password key exists in the
    // schema at all (structural check — the password cannot leak because it
    // is never a configuration key; R-005-03).
    {
        write_conf("database.name=kepler1007\ndatabase.user=u\n"
                   "database.ca_file=/tmp/ca.pem\n"
                   "database.password=secret-value\n");
        const auto result = load_from(&temp_file, nullptr);
        check(!result, "CFG-password-key-not-in-schema");
    }

    std::cout << "kepler_validation_server: " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed\n";
    return g_failures == 0 ? 0 : 1;
}
