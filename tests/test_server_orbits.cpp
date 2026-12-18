// K1007-012 Phase 3: dedicated-server active-orbit read path and
// Keplerian propagation validation (REQ-012-006; REQ-012-007 subset
// "server loading and long-time numerical propagation").
//
// Coverage, all database-free, network-free, environment-free and fully
// deterministic (the ONLY inputs are compile-time fixture rows; the live
// MariaDB variants live in the opt-in gated suites, never here):
//   PROP-*  Kepler solver semantics (Newton-Raphson seed/cap/tolerance,
//           Kepler-equation residual), 3-1-3 rotation identities,
//           propagation invariants (circular radius constancy,
//           periapsis/apoapsis, period recovery, determinism), the
//           2-years + 14-days + 23-minutes uptime case, and fail-closed
//           input validation (non-finite, non-positive, overflow);
//   GOLD-*  named-case golden propagation over REAL activated-orbit
//           elements (Kepler-1007 b, BD-10 3166 b, Kepler-32 b,
//           Kepler-32 c, BD+15 2375 b): bit-exact agreement with the
//           K1007-008 §3 reference operation order at six epochs
//           including the uptime case, plus radius-band invariants;
//   LOAD-*  the loader's orbits read path over a fake IQuerySource:
//           zero-orbit startup, partial activation, parent hierarchy
//           (including a deep chain), invalid references (unknown
//           body/parent, self-orbit, cross-system parent, cycles),
//           schema-range violations, NULL/duplicate/drift rows, query
//           failure, and a SELECT-only statement audit proving the
//           loader never activates anything at startup;
//   HIER-*  K1007-013 Phase 3 hierarchical composition (REQ-013-006):
//           chain construction over the loaded moon -> planet -> star
//           hierarchy, absolute-position identity against the validated
//           two-body propagator, high-eccentricity radius/triangle
//           bounds (no circular-only shortcut), parent motion, per-link
//           epochs, repeatability (within and across loads), the
//           2-years + 14-days + 23-minutes uptime case, zero-moon-system
//           startup, deferred-parent startup (load succeeds; absolute
//           position fails closed), and a bit-exact golden cross-check of
//           the committed 11 Com b / 11 Com-M01 elements against a
//           hand-composed reference sum.
//
// Named-case fixture provenance (retained-input reproducibility): the
// element rows below are the draft orbit_solutions rows of the pinned
// review snapshot — source nasa-nexsci-pscomppars/20261214T211546Z,
// generator universe-populate/0.1.0, seed 20261215, manifest state_hash
// 433ba8d3… (K1007-012 review-manifest-v1.json). They are exactly the
// values the gated activation engine writes to `orbits` for these five
// approved P1_derived candidates, so the rebuild replay (REQ-012-008)
// reproduces them bit-for-bit. The two deferred named cases (BEBOP-4
// AB b, 2MASS J01033563-5515561 AB b) never receive an orbit row and
// therefore have no propagation fixture here — deferred candidates are
// covered by the activation tests (recorded BIND-CIRCUMBINARY-INCOMPLETE
// blocker) and the final report.
//
// Uptime convention (REQ-012-006 "2 years + 14 days + 23 minutes"): the
// repository defines game time as a linear BJD day offset with no
// leap-year or Julian-year convention (orbital_math.hpp §epoch map), so
// this suite defines 2 years := 2 × 365 days = 730 days. Uptime =
// 730 d + 14 d + 23 min = 744 d + 23 min = 64 282 980 s =
// 64 282 980 000 000 µs on the epoch_game_us axis. Documented in
// evidence/simulation-tests.md.
//
// No assert(): every check is an explicit result inspection that stays
// active in Release. main() returns non-zero on the first failure batch.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "server/query_source.hpp"
#include "server/universe_loader.hpp"
#include "sim/hierarchical_positions.hpp"
#include "sim/kepler_propagation.hpp"
#include "sim/universe.hpp"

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

void check_close(double actual, double expected, double rel_tol,
                 std::string_view what) {
    ++g_checks;
    const double scale = std::max(std::fabs(actual), std::fabs(expected));
    if (!(scale > 0.0) || std::fabs(actual - expected) > rel_tol * scale) {
        ++g_failures;
        std::cerr << "FAIL: " << what << " (actual=" << actual << ", expected="
                  << expected << ")\n";
    }
}

bool contains(std::string_view haystack, std::string_view needle) {
    return haystack.find(needle) != std::string_view::npos;
}

// ── reference replica (K1007-008 §3, verbatim from the live-reference
//    implementation in tests/test_schema_live.cpp). Used ONLY for the
//    bit-exact GOLD comparisons of the production propagator's operation
//    order. The reference expresses time in seconds on the same axis; the
//    production module converts the stored game-time MICROSECOND integer
//    to seconds first (the DB stores epoch_game_us), which is the one
//    deliberate difference and is exact for the integer microsecond
//    timestamps used here.
constexpr double kRefPi = 3.14159265358979323846;

struct RefVec3 {
    double x{0};
    double y{0};
    double z{0};
};

bool ref_solve_kepler(double mean_anomaly_rad, double e, double& out_eccentric) {
    double E = mean_anomaly_rad; // seed E0 = M
    for (int iteration = 0; iteration < 50; ++iteration) {
        const double f = E - e * std::sin(E) - mean_anomaly_rad;
        const double fp = 1.0 - e * std::cos(E);
        const double delta = f / fp;
        E -= delta;
        if (std::fabs(delta) < 1e-14) {
            out_eccentric = E;
            return true;
        }
    }
    return false;
}

RefVec3 ref_rotate_to_inertial(const RefVec3& perifocal, double i_deg,
                               double omega_deg, double node_deg) {
    const double i = i_deg * kRefPi / 180.0;
    const double w = omega_deg * kRefPi / 180.0;
    const double n = node_deg * kRefPi / 180.0;
    const double cw = std::cos(w), sw = std::sin(w);
    const double cn = std::cos(n), sn = std::sin(n);
    const double ci = std::cos(i), si = std::sin(i);
    RefVec3 out;
    out.x = perifocal.x * (cn * cw - sn * sw * ci) -
            perifocal.y * (cn * sw + sn * cw * ci);
    out.y = perifocal.x * (sn * cw + cn * sw * ci) -
            perifocal.y * (sn * sw - cn * cw * ci);
    out.z = perifocal.x * (sw * si) + perifocal.y * (cw * si);
    return out;
}

struct RefElements {
    double a{0};
    double e{0};
    double inclination{0};
    double node{0};
    double periapsis{0};
    double m0_deg{0};
    std::int64_t epoch{0};
    double mu{0};
};

RefVec3 ref_star_position(const RefElements& elements, double t_seconds) {
    const double period = 2.0 * kRefPi * std::sqrt(elements.a * elements.a *
                                                   elements.a / elements.mu);
    const double mean_motion = 2.0 * kRefPi / period;
    double mean_anomaly =
        elements.m0_deg * kRefPi / 180.0 +
        mean_motion * static_cast<double>(t_seconds - elements.epoch);
    // Wrap into [0, 2π) for solver conditioning.
    mean_anomaly = std::fmod(mean_anomaly, 2.0 * kRefPi);
    if (mean_anomaly < 0) {
        mean_anomaly += 2.0 * kRefPi;
    }
    double E = 0;
    if (!ref_solve_kepler(mean_anomaly, elements.e, E)) {
        return {};
    }
    const RefVec3 perifocal{elements.a * (std::cos(E) - elements.e),
                            elements.a * std::sqrt(1.0 - elements.e * elements.e) *
                                std::sin(E),
                            0.0};
    return ref_rotate_to_inertial(perifocal, elements.inclination,
                                  elements.periapsis, elements.node);
}

// ── named-case fixtures (draft orbit_solutions rows, see header) ─────────
struct NamedFixture {
    const char* name;
    kepler::sim::KeplerElements elements;
};

const NamedFixture kNamedFixtures[] = {
    {"Kepler-1007 b",
     {7180697793.6, 0.0, 89.94, 205.58909170754737, 125.92411870415245,
      62.63677708070525, 0, 7.283402842625579e19}},
    {"BD-10 3166 b",
     {5983914828.0, 0.02, 3.3575084170490754, 335.08037828766714,
      213.1386251783907, 9.43926919863543, 0, 9.315212924408662e19}},
    {"Kepler-32 b",
     {7479893535.0, 0.0, 89.92, 87.1269623754329, 303.72836956507217,
      144.0713125357369, 0, 6.355239852984826e19}},
    {"Kepler-32 c",
     {13463808363.0, 0.0, 89.97, 358.7441506631927, 208.6882213727812,
      103.65932065529995, 0, 1.6850063797717864e20}},
    {"BD+15 2375 b",
     {86168373523.2, 0.001, 0.5838878004422576, 22.824946616373573,
      141.72545539005677, 314.1835269547053, 0, 1.4412689223047406e20}},
};

// 2 years + 14 days + 23 minutes of uptime, in game-time microseconds
// (2 years := 730 days; see the header for the convention).
constexpr std::int64_t kUptimeGameUs = 64'282'980'000'000LL;

double orbital_period_seconds(const kepler::sim::KeplerElements& elements) {
    return 2.0 * kRefPi * std::sqrt(elements.semi_major_axis_m *
                                        elements.semi_major_axis_m *
                                        elements.semi_major_axis_m /
                                    elements.mu_m3_s2);
}

double vec_norm(const kepler::sim::Vec3d& v) {
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

// ── fake query source (loader tests) ──────────────────────────────────────
using kepler::server::QueryRow;
using kepler::server::QueryValue;

QueryValue int_val(std::int64_t value) {
    QueryValue v;
    v.kind = QueryValue::Kind::Integer;
    v.integer = value;
    return v;
}

QueryValue dbl(double value) {
    QueryValue v;
    v.kind = QueryValue::Kind::Double;
    v.number = value;
    return v;
}

QueryValue txt(std::string value) {
    QueryValue v;
    v.kind = QueryValue::Kind::Text;
    v.text = std::move(value);
    return v;
}

QueryValue nul() { return QueryValue{}; }

class FakeQuerySource final : public kepler::server::IQuerySource {
public:
    struct Expectation final {
        std::string contains;
        std::vector<QueryRow> rows;
        bool ok{true};
        std::string error;
        bool consumed{false};
    };

    void expect(std::string contains, std::vector<QueryRow> rows) {
        expectations_.push_back(
            {std::move(contains), std::move(rows), true, {}, false});
    }
    void expect_failure(std::string contains, std::string error) {
        expectations_.push_back({std::move(contains), {}, false,
                                 std::move(error), false});
    }

    bool query(std::string_view sql, std::vector<QueryRow>& rows_out,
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

    std::vector<Expectation> expectations_;

private:
    std::vector<std::string> issued_;
};

// Standard fixture universe: one system (Kepler-1007, origin), one star
// (body 1) and two planets (bodies 2, 3).
std::vector<QueryRow> standard_system_rows() {
    return {QueryRow{int_val(1), txt("Kepler-1007"), nul(), int_val(1),
                     txt("exact"), dbl(0.0), dbl(0.0), dbl(0.0)}};
}

QueryRow planet_body_row(std::int64_t body_id, std::int64_t system_id,
                         const char* type_key) {
    return QueryRow{int_val(body_id), int_val(system_id), txt(type_key),
                    nul(), nul(), nul(), txt("unknown"), nul(),
                    txt("unknown")};
}

std::vector<QueryRow> standard_body_rows() {
    return {planet_body_row(1, 1, "star"), planet_body_row(2, 1, "planet"),
            planet_body_row(3, 1, "planet")};
}

std::vector<QueryRow> standard_type_rows() {
    return {QueryRow{txt("star")}, QueryRow{txt("planet")},
            QueryRow{txt("moon")}, QueryRow{txt("barycenter")},
            QueryRow{txt("asteroid_field")}};
}

// One orbit row with sane defaults (the V003 CHECK ranges).
QueryRow orbit_row(std::int64_t body_id, std::int64_t parent_id,
                   double a = 1.0e11, double e = 0.1, double inc = 5.0,
                   double node = 100.0, double peri = 50.0, double m0 = 200.0,
                   std::int64_t epoch = 0, double mu = 1.0e20) {
    return QueryRow{int_val(body_id), int_val(parent_id), dbl(a), dbl(e),
                    dbl(inc), dbl(node), dbl(peri), dbl(m0), int_val(epoch),
                    dbl(mu)};
}

struct LoaderRun final {
    kepler::server::UniverseLoadReport report;
    kepler::sim::Universe universe;
    std::vector<std::string> issued;
};

LoaderRun run_loader(std::vector<QueryRow> system_rows,
                     std::vector<QueryRow> body_rows,
                     std::vector<QueryRow> orbit_rows) {
    FakeQuerySource source;
    source.expect("FROM body_types", standard_type_rows());
    source.expect("FROM systems", std::move(system_rows));
    source.expect("FROM celestial_bodies", std::move(body_rows));
    source.expect("FROM orbits", std::move(orbit_rows));
    LoaderRun run;
    run.report = kepler::server::load_universe(source, run.universe);
    run.issued = source.issued();
    return run;
}

// ── K1007-013 Phase 3 fixtures (HIER sections) ─────────────────────────────

// The REAL committed elements of 11 Com b (planet, body_id 4) and
// 11 Com-M01 (moon, body_id 401), read from the development database
// kepler1007 (run_id 6 committed moon apply). Each captured literal was
// verified bit-exact against the stored DOUBLE by SQL equality comparison
// during test development (test development log: assignment progress).
// Both orbits carry epoch_game_us = 0 (inherited from K1007-012 planet
// epochs). Source: `orbits` joined to `celestial_bodies`, ordered by
// body_id 4 and 401.
struct HierFixture {
    kepler::sim::KeplerElements planet;
    kepler::sim::KeplerElements moon;
};

const HierFixture kHier11Com = {
    // 11 Com b (planet around the system star).
    {176226291684.59998, 0.238, 0.4042332619732786, 140.20795131252228,
     192.98462285819676, 6.170601157245557, 0, 2.770606066416812e20},
    // 11 Com-M01 (moon around 11 Com b).
    {613789596.639148, 0.010797680373322245, 4.730473331087753,
     35.08309763868452, 194.6019576300914, 28.942075506718794, 0,
     1.9590911144097626e18},
};

// Two-system fixture universe for the HIER composition sections:
//   system 1 (Kepler-1007, origin): star 1, planets 2+3 (both orbiting the
//     star), moons 4+5 (both orbiting planet 2);
//   system 2 (ZeroMoon): star 6, planet 7 (orbiting the star, NO moons —
//     the zero-moon-system startup case).
std::vector<QueryRow> hier_system_rows() {
    auto rows = standard_system_rows();
    rows.push_back(QueryRow{int_val(2), txt("ZeroMoon"), nul(), int_val(0),
                            txt("unknown"), nul(), nul(), nul()});
    return rows;
}

std::vector<QueryRow> hier_body_rows() {
    auto rows = standard_body_rows(); // star 1, planet 2, planet 3
    rows.push_back(planet_body_row(4, 1, "moon"));
    rows.push_back(planet_body_row(5, 1, "moon"));
    rows.push_back(planet_body_row(6, 2, "star"));
    rows.push_back(planet_body_row(7, 2, "planet"));
    return rows;
}

std::vector<QueryRow> hier_orbit_rows() {
    return {orbit_row(2, 1),                          // planet 2 -> star
            orbit_row(3, 1),                          // planet 3 -> star
            orbit_row(4, 2, 1.0e8, 0.05, 5.0, 100.0, 50.0, 200.0, 0, 1.0e16),
            orbit_row(5, 2, 2.0e8, 0.02, 1.0, 20.0, 80.0, 10.0, 0, 4.0e16),
            orbit_row(7, 6)};                         // ZeroMoon planet
}

// Reads a body's attached orbit back as production KeplerElements (the
// fixture orbits are known to be attached; the loader guarantees it).
kepler::sim::KeplerElements hier_elements(const kepler::sim::Universe& universe,
                                          std::uint64_t body_id) {
    const kepler::sim::BodyInfo* body = universe.find_body(body_id);
    const kepler::sim::OrbitInfo& orbit = *body->orbit;
    return {orbit.semi_major_axis_m, orbit.eccentricity, orbit.inclination_deg,
            orbit.lon_asc_node_deg, orbit.arg_periapsis_deg,
            orbit.mean_anomaly_at_epoch_deg, orbit.epoch_game_us,
            orbit.mu_m3_s2};
}

// Field-exact element comparison (bit-exact, including signed zeros via ==).
bool same_elements(const kepler::sim::KeplerElements& a,
                   const kepler::sim::KeplerElements& b) {
    return a.semi_major_axis_m == b.semi_major_axis_m &&
           a.eccentricity == b.eccentricity &&
           a.inclination_deg == b.inclination_deg &&
           a.lon_asc_node_deg == b.lon_asc_node_deg &&
           a.arg_periapsis_deg == b.arg_periapsis_deg &&
           a.mean_anomaly_at_epoch_deg == b.mean_anomaly_at_epoch_deg &&
           a.epoch_game_us == b.epoch_game_us && a.mu_m3_s2 == b.mu_m3_s2;
}

} // namespace

int main() {
    // ═══ PROP: Kepler solver semantics ════════════════════════════════════
    {
        double E = -1.0;
        std::string error;
        check(kepler::sim::solve_kepler(0.0, 0.9, E, error) && E == 0.0,
              "PROP-solver-M0-gives-E0-exact");
        check(kepler::sim::solve_kepler(3.14159265358979323846, 0.0, E, error) &&
                  E == 3.14159265358979323846,
              "PROP-solver-Mpi-e0-gives-Epi-exact");
        // Kepler-equation residual over an eccentricity/anomaly grid.
        const double eccs[] = {0.0, 0.1, 0.5, 0.9, 0.99};
        const double ms[] = {0.05, 0.5, 1.0, 3.14159265358979323846, 4.0, 5.5,
                             6.2};
        bool residual_ok = true;
        for (const double e : eccs) {
            for (const double m : ms) {
                double solved = 0.0;
                if (!kepler::sim::solve_kepler(m, e, solved, error)) {
                    residual_ok = false;
                    break;
                }
                const double residual =
                    std::fabs(solved - e * std::sin(solved) - m);
                if (!(residual <= 1e-12)) {
                    residual_ok = false;
                }
            }
        }
        check(residual_ok, "PROP-solver-residual-grid-le-1e-12");
    }

    // ═══ PROP: 3-1-3 rotation identities ══════════════════════════════════
    {
        // i = 0, ω = 0, Ω = 0 is the exact identity on the perifocal plane.
        const kepler::sim::Vec3d in{3.0, -4.0, 0.0};
        const auto out = kepler::sim::rotate_to_inertial(in, 0.0, 0.0, 0.0);
        check(out.x == 3.0 && out.y == -4.0 && out.z == 0.0,
              "PROP-rotate-identity-bitexact");
        // i = 90°, ω = Ω = 0: R_x(90°) maps perifocal +y onto +z.
        const kepler::sim::Vec3d along_y{0.0, 1.0, 0.0};
        const auto tilted =
            kepler::sim::rotate_to_inertial(along_y, 90.0, 0.0, 0.0);
        check(std::fabs(tilted.x) <= 1e-12 && tilted.z >= 1.0 - 1e-12 &&
                  std::fabs(tilted.y) <= 1e-12,
              "PROP-rotate-x90-maps-y-to-z");
        // Norm preservation on a non-trivial rotation.
        const auto rotated =
            kepler::sim::rotate_to_inertial(in, 37.5, 121.25, 289.75);
        check_close(vec_norm(rotated), vec_norm(in), 1e-12,
                    "PROP-rotate-preserves-norm");
    }

    // ═══ PROP: circular radius constancy + period recovery ════════════════
    {
        const NamedFixture& fixture = kNamedFixtures[0]; // Kepler-1007 b, e=0
        const double period_s = orbital_period_seconds(fixture.elements);
        bool radius_ok = true;
        for (int k = 0; k <= 8; ++k) {
            const std::int64_t t_us = static_cast<std::int64_t>(
                std::llround(period_s * 1.0e6 * k / 4.0));
            kepler::sim::Vec3d position;
            std::string error;
            if (!kepler::sim::propagate_position(fixture.elements, t_us,
                                                 position, error)) {
                radius_ok = false;
                break;
            }
            if (std::fabs(vec_norm(position) - fixture.elements.semi_major_axis_m) >
                1e-9 * fixture.elements.semi_major_axis_m) {
                radius_ok = false;
            }
        }
        check(radius_ok, "PROP-circular-radius-constant-quarter-phases");

        // Period recovery: pos(t) ≈ pos(t + P) for every named fixture.
        bool recovery_ok = true;
        for (const NamedFixture& named : kNamedFixtures) {
            const double p_us = std::llround(orbital_period_seconds(
                named.elements) * 1.0e6);
            kepler::sim::Vec3d at_epoch;
            kepler::sim::Vec3d after_period;
            std::string error;
            if (!kepler::sim::propagate_position(named.elements, 0, at_epoch,
                                                 error) ||
                !kepler::sim::propagate_position(named.elements, p_us,
                                                 after_period, error)) {
                recovery_ok = false;
                break;
            }
            const double drift = std::hypot(
                std::hypot(at_epoch.x - after_period.x,
                           at_epoch.y - after_period.y),
                at_epoch.z - after_period.z);
            if (!(drift <= 1e-9 * named.elements.semi_major_axis_m)) {
                recovery_ok = false;
            }
        }
        check(recovery_ok, "PROP-period-recovery-all-named");
    }

    // ═══ PROP: periapsis/apoapsis of an eccentric orbit ═══════════════════
    {
        kepler::sim::KeplerElements elements;
        elements.semi_major_axis_m = 1.0e11;
        elements.eccentricity = 0.5;
        elements.inclination_deg = 0.0;
        elements.lon_asc_node_deg = 0.0;
        elements.arg_periapsis_deg = 0.0;
        elements.mean_anomaly_at_epoch_deg = 0.0;
        elements.epoch_game_us = 0;
        elements.mu_m3_s2 = 1.0e20;
        const double period_s = orbital_period_seconds(elements);

        kepler::sim::Vec3d peri;
        std::string error;
        check(kepler::sim::propagate_position(elements, 0, peri, error) &&
                  std::fabs(vec_norm(peri) - 0.5e11) <= 1e-6,
              "PROP-periapsis-distance-a-one-minus-e");

        const std::int64_t half_period_us =
            static_cast<std::int64_t>(std::llround(period_s * 0.5 * 1.0e6));
        kepler::sim::Vec3d apo;
        check(kepler::sim::propagate_position(elements, half_period_us, apo,
                                              error) &&
                  std::fabs(vec_norm(apo) - 1.5e11) <= 1e-3,
              "PROP-apoapsis-distance-a-one-plus-e");
        // The two positions are antiparallel through the focus: zero cross
        // product (directions collinear) and a negative dot product
        // (opposite sides). Not a zero SUM — the apsides are at different
        // distances from the focus for e > 0.
        const double cross = peri.x * apo.y - peri.y * apo.x;
        const double dot = peri.x * apo.x + peri.y * apo.y;
        check(std::fabs(cross) <= 1e-9 * vec_norm(peri) * vec_norm(apo),
              "PROP-apsides-antiparallel");
        check(dot < 0.0, "PROP-apsides-opposite-sides");
    }

    // ═══ PROP: determinism ════════════════════════════════════════════════
    {
        const NamedFixture& fixture = kNamedFixtures[1]; // BD-10 3166 b, e=0.02
        kepler::sim::Vec3d first;
        kepler::sim::Vec3d second;
        std::string error;
        check(kepler::sim::propagate_position(fixture.elements, kUptimeGameUs,
                                              first, error) &&
                  kepler::sim::propagate_position(fixture.elements,
                                                  kUptimeGameUs, second,
                                                  error) &&
                  first.x == second.x && first.y == second.y &&
                      first.z == second.z,
              "PROP-deterministic-bitidentical");
    }

    // ═══ PROP: fail-closed input validation ═══════════════════════════════
    {
        kepler::sim::KeplerElements good;
        good.semi_major_axis_m = 1.0e11;
        good.eccentricity = 0.2;
        good.inclination_deg = 10.0;
        good.lon_asc_node_deg = 20.0;
        good.arg_periapsis_deg = 30.0;
        good.mean_anomaly_at_epoch_deg = 40.0;
        good.epoch_game_us = 0;
        good.mu_m3_s2 = 1.0e20;

        struct InvalidCase {
            const char* what;
            kepler::sim::KeplerElements elements;
            std::int64_t game_time_us{0};
        };
        std::vector<InvalidCase> invalid;
        {
            auto bad = good;
            bad.mu_m3_s2 = 0.0;
            invalid.push_back({"PROP-reject-mu-zero", bad, 0});
        }
        {
            auto bad = good;
            bad.mu_m3_s2 = -1.0;
            invalid.push_back({"PROP-reject-mu-negative", bad, 0});
        }
        {
            auto bad = good;
            bad.semi_major_axis_m = 0.0;
            invalid.push_back({"PROP-reject-a-zero", bad, 0});
        }
        {
            auto bad = good;
            bad.semi_major_axis_m = -5.0;
            invalid.push_back({"PROP-reject-a-negative", bad, 0});
        }
        {
            auto bad = good;
            bad.eccentricity = 1.0;
            invalid.push_back({"PROP-reject-e-one", bad, 0});
        }
        {
            auto bad = good;
            bad.eccentricity = -0.1;
            invalid.push_back({"PROP-reject-e-negative", bad, 0});
        }
        {
            auto bad = good;
            bad.semi_major_axis_m = std::numeric_limits<double>::quiet_NaN();
            invalid.push_back({"PROP-reject-a-nan", bad, 0});
        }
        {
            auto bad = good;
            bad.mu_m3_s2 = std::numeric_limits<double>::quiet_NaN();
            invalid.push_back({"PROP-reject-mu-nan", bad, 0});
        }
        {
            auto bad = good;
            bad.mean_anomaly_at_epoch_deg =
                std::numeric_limits<double>::quiet_NaN();
            invalid.push_back({"PROP-reject-M0-nan", bad, 0});
        }
        {
            auto bad = good;
            bad.inclination_deg = std::numeric_limits<double>::infinity();
            invalid.push_back({"PROP-reject-i-infinite", bad, 0});
        }
        {
            auto bad = good;
            bad.epoch_game_us = 1;
            invalid.push_back({"PROP-reject-epoch-overflow", bad,
                               std::numeric_limits<std::int64_t>::min()});
        }
        for (const InvalidCase& invalid_case : invalid) {
            kepler::sim::Vec3d position{1.0, 2.0, 3.0}; // sentinel
            std::string error;
            const bool ok = kepler::sim::propagate_position(
                invalid_case.elements, invalid_case.game_time_us, position,
                error);
            check(!ok && !error.empty(), invalid_case.what);
            check(position.x == 1.0 && position.y == 2.0 && position.z == 3.0,
                  std::string(invalid_case.what) + "-output-untouched");
        }

        // Positive control: large but in-range game time is NOT rejected
        // (the overflow guard is exact, not a range limit).
        kepler::sim::Vec3d position;
        std::string error;
        good.epoch_game_us = 1;
        check(kepler::sim::propagate_position(
                  good, std::numeric_limits<std::int64_t>::max() - 1, position,
                  error) &&
                  std::isfinite(position.x),
              "PROP-large-game-time-not-falsely-rejected");
    }

    // ═══ GOLD: named cases over six epochs, bit-exact vs the reference ════
    {
        for (const NamedFixture& fixture : kNamedFixtures) {
            const std::string tag(fixture.name);
            const double period_s = orbital_period_seconds(fixture.elements);
            const std::int64_t timestamps_us[] = {
                0,
                static_cast<std::int64_t>(
                    std::llround(period_s * 0.25 * 1.0e6)),
                static_cast<std::int64_t>(
                    std::llround(period_s * 0.5 * 1.0e6)),
                static_cast<std::int64_t>(std::llround(period_s * 1.0e6)),
                static_cast<std::int64_t>(
                    std::llround(period_s * 2.37 * 1.0e6)),
                kUptimeGameUs,
            };
            const RefElements reference{
                fixture.elements.semi_major_axis_m,
                fixture.elements.eccentricity,
                fixture.elements.inclination_deg,
                fixture.elements.lon_asc_node_deg,
                fixture.elements.arg_periapsis_deg,
                fixture.elements.mean_anomaly_at_epoch_deg,
                fixture.elements.epoch_game_us,
                fixture.elements.mu_m3_s2};
            for (const std::int64_t t_us : timestamps_us) {
                kepler::sim::Vec3d position;
                std::string error;
                const bool ok = kepler::sim::propagate_position(
                    fixture.elements, t_us, position, error);
                check(ok, "GOLD-" + tag + "-propagates-t=" +
                              std::to_string(t_us) + ": " + error);
                if (!ok) {
                    continue;
                }
                // Bit-exact agreement with the K1007-008 §3 reference
                // operation order (epoch=0 fixtures: the reference's
                // seconds expression and the production µs conversion
                // coincide exactly).
                const RefVec3 expected =
                    ref_star_position(reference,
                                      static_cast<double>(t_us) / 1.0e6);
                check(position.x == expected.x && position.y == expected.y &&
                          position.z == expected.z,
                      "GOLD-" + tag + "-bitexact-t=" + std::to_string(t_us));
                // Radius band: a(1−e) ≤ |r| ≤ a(1+e).
                const double norm = vec_norm(position);
                const double a = fixture.elements.semi_major_axis_m;
                const double e = fixture.elements.eccentricity;
                check(norm >= a * (1.0 - e) * (1.0 - 1e-9) &&
                          norm <= a * (1.0 + e) * (1.0 + 1e-9),
                      "GOLD-" + tag + "-radius-band-t=" + std::to_string(t_us));
            }
        }
    }

    // ═══ GOLD: K1007-008 §6.3 element golden (Kepler-1007 b) ══════════════
    {
        const NamedFixture& fixture = kNamedFixtures[0];
        check(fixture.elements.inclination_deg == 89.94,
              "GOLD-kepler1007b-inclination-89.94-verbatim");
        check(fixture.elements.eccentricity == 0.0,
              "GOLD-kepler1007b-eccentricity-zero");
        check_close(fixture.elements.mu_m3_s2, 7.2834028426e19, 1e-9,
                    "GOLD-kepler1007b-mu-golden");
        check(fixture.elements.epoch_game_us == 0,
              "GOLD-kepler1007b-epoch-zero");
    }

    // ═══ GOLD: the long-uptime case across the whole fixture set ══════════
    {
        for (const NamedFixture& fixture : kNamedFixtures) {
            kepler::sim::Vec3d position;
            std::string error;
            const bool ok = kepler::sim::propagate_position(
                fixture.elements, kUptimeGameUs, position, error);
            check(ok, std::string("GOLD-uptime-") + fixture.name + ": " +
                          error);
            if (!ok) {
                continue;
            }
            check(std::isfinite(position.x) && std::isfinite(position.y) &&
                      std::isfinite(position.z),
                  std::string("GOLD-uptime-finite-") + fixture.name);
            const double norm = vec_norm(position);
            const double a = fixture.elements.semi_major_axis_m;
            const double e = fixture.elements.eccentricity;
            check(norm >= a * (1.0 - e) * (1.0 - 1e-9) &&
                      norm <= a * (1.0 + e) * (1.0 + 1e-9),
                  std::string("GOLD-uptime-band-") + fixture.name);
        }
    }

    // ═══ LOAD: zero active orbits (pre-activation startup succeeds) ═══════
    {
        LoaderRun run = run_loader(standard_system_rows(),
                                   standard_body_rows(), {});
        check(run.report.success, "LOAD-zero-orbits-success");
        check_eq(run.report.counts.orbits, 0, "LOAD-zero-orbits-count");
        check_eq(run.report.counts.systems, 1, "LOAD-zero-orbits-systems");
        check_eq(run.report.counts.bodies, 3, "LOAD-zero-orbits-bodies");
        const kepler::sim::BodyInfo* planet = run.universe.find_body(2);
        check(planet != nullptr && !planet->orbit.has_value(),
              "LOAD-zero-orbits-body-has-no-orbit");
    }

    // Asteroid definitions/runtime live outside celestial_bodies and are
    // projected through the bounded asteroid read API. Systems with no
    // planets or fields, including unresolved binary hosts, must still load;
    // the base universe loader must not require asteroid rows.
    {
        LoaderRun planetless = run_loader(
            standard_system_rows(), {planet_body_row(1, 1, "star")}, {});
        check(planetless.report.success,
              "LOAD-planetless-no-asteroid-fields-success");
        check_eq(planetless.report.counts.systems, 1,
                 "LOAD-planetless-no-asteroid-fields-system-count");
        check_eq(planetless.report.counts.bodies, 1,
                 "LOAD-planetless-no-asteroid-fields-body-count");
        check_eq(planetless.report.counts.planets, 0,
                 "LOAD-planetless-no-asteroid-fields-planet-count");
        const bool no_asteroid_query = std::none_of(
            planetless.issued.begin(), planetless.issued.end(),
            [](const std::string& sql) {
                return sql.find("asteroid_") != std::string::npos;
            });
        check(no_asteroid_query,
              "LOAD-planetless-no-asteroid-table-dependency");

        auto binary_bodies =
            std::vector<QueryRow>{planet_body_row(1, 1, "star"),
                                  planet_body_row(2, 1, "star"),
                                  planet_body_row(3, 1, "barycenter")};
        LoaderRun binary_without_orbits =
            run_loader(standard_system_rows(), binary_bodies, {});
        check(binary_without_orbits.report.success,
              "LOAD-binary-deferred-asteroid-host-success");
        check_eq(binary_without_orbits.report.counts.stars, 2,
                 "LOAD-binary-deferred-asteroid-host-star-count");
        check_eq(binary_without_orbits.report.counts.orbits, 0,
                 "LOAD-binary-deferred-asteroid-host-no-active-orbits");

        LoaderRun binary_with_orbits = run_loader(
            standard_system_rows(), std::move(binary_bodies),
            {orbit_row(1, 3), orbit_row(2, 3)});
        check(binary_with_orbits.report.success,
              "LOAD-binary-asteroid-host-hierarchy-success");
        check_eq(binary_with_orbits.report.counts.orbits, 2,
                 "LOAD-binary-asteroid-host-hierarchy-orbit-count");
        const auto* primary = binary_with_orbits.universe.find_body(1);
        const auto* secondary = binary_with_orbits.universe.find_body(2);
        check(primary != nullptr && primary->orbit.has_value() &&
                  primary->orbit->parent_body_id == 3 && secondary != nullptr &&
                  secondary->orbit.has_value() &&
                  secondary->orbit->parent_body_id == 3,
              "LOAD-binary-asteroid-hosts-resolve-to-barycenter");
    }

    // ═══ LOAD: full activation (hierarchy star <- planet, planet) ═════════
    {
        LoaderRun run = run_loader(
            standard_system_rows(), standard_body_rows(),
            {orbit_row(2, 1), orbit_row(3, 1)});
        check(run.report.success, "LOAD-full-success");
        check_eq(run.report.counts.orbits, 2, "LOAD-full-orbit-count");
        const kepler::sim::BodyInfo* planet_b = run.universe.find_body(2);
        check(planet_b != nullptr && planet_b->orbit.has_value() &&
                  planet_b->orbit->parent_body_id == 1 &&
                  planet_b->orbit->semi_major_axis_m == 1.0e11 &&
                  planet_b->orbit->mu_m3_s2 == 1.0e20,
              "LOAD-full-orbit-attached-fields");
        const kepler::sim::BodyInfo* star = run.universe.find_body(1);
        check(star != nullptr && !star->orbit.has_value(),
              "LOAD-full-star-has-no-orbit");
    }

    // ═══ LOAD: partial activation (one planet orbit, one not) ═════════════
    {
        LoaderRun run = run_loader(standard_system_rows(),
                                   standard_body_rows(), {orbit_row(2, 1)});
        check(run.report.success, "LOAD-partial-success");
        check_eq(run.report.counts.orbits, 1, "LOAD-partial-orbit-count");
        check(run.universe.find_body(3) != nullptr &&
                  !run.universe.find_body(3)->orbit.has_value(),
              "LOAD-partial-missing-orbit-tolerated");
    }

    // ═══ LOAD: deep chain (star <- planet <- moon) terminates ═════════════
    {
        auto body_rows = standard_body_rows();
        body_rows.push_back(planet_body_row(4, 1, "moon"));
        LoaderRun run = run_loader(standard_system_rows(), body_rows,
                                   {orbit_row(2, 1), orbit_row(4, 2)});
        check(run.report.success, "LOAD-deep-chain-success");
        check_eq(run.report.counts.orbits, 2, "LOAD-deep-chain-count");
        const kepler::sim::BodyInfo* moon = run.universe.find_body(4);
        check(moon != nullptr && moon->orbit.has_value() &&
                  moon->orbit->parent_body_id == 2,
              "LOAD-deep-chain-moon-parent");
    }

    // ═══ LOAD: invalid references (fail closed, actionable) ═══════════════
    {
        LoaderRun unknown_body = run_loader(
            standard_system_rows(), standard_body_rows(), {orbit_row(99, 1)});
        check(!unknown_body.report.success &&
                  contains(unknown_body.report.error, "99") &&
                  contains(unknown_body.report.error, "not loaded"),
              "LOAD-unknown-body-rejected-actionable");

        LoaderRun unknown_parent = run_loader(
            standard_system_rows(), standard_body_rows(), {orbit_row(2, 99)});
        check(!unknown_parent.report.success &&
                  contains(unknown_parent.report.error, "99") &&
                  contains(unknown_parent.report.error, "unknown parent"),
              "LOAD-unknown-parent-rejected-actionable");

        LoaderRun self = run_loader(standard_system_rows(),
                                    standard_body_rows(), {orbit_row(2, 2)});
        check(!self.report.success &&
                  contains(self.report.error, "cannot orbit itself"),
              "LOAD-self-orbit-rejected");

        // Cross-system parent: system 2 with its own star (body 4).
        auto system_rows = standard_system_rows();
        system_rows.push_back(QueryRow{int_val(2), txt("Other"), nul(),
                                       int_val(0), txt("unknown"), nul(),
                                       nul(), nul()});
        auto body_rows = standard_body_rows();
        body_rows.push_back(planet_body_row(4, 2, "star"));
        LoaderRun cross = run_loader(std::move(system_rows),
                                     std::move(body_rows), {orbit_row(2, 4)});
        check(!cross.report.success &&
                  contains(cross.report.error, "same system"),
              "LOAD-cross-system-parent-rejected");

        LoaderRun two_cycle = run_loader(standard_system_rows(),
                                         standard_body_rows(),
                                         {orbit_row(2, 3), orbit_row(3, 2)});
        check(!two_cycle.report.success &&
                  contains(two_cycle.report.error, "cycle"),
              "LOAD-two-cycle-rejected");

        auto deep_bodies = standard_body_rows();
        deep_bodies.push_back(planet_body_row(4, 1, "planet"));
        LoaderRun three_cycle = run_loader(
            standard_system_rows(), deep_bodies,
            {orbit_row(2, 3), orbit_row(3, 4), orbit_row(4, 2)});
        check(!three_cycle.report.success &&
                  contains(three_cycle.report.error, "cycle"),
              "LOAD-three-cycle-rejected");
    }

    // ═══ LOAD: schema-range violations (V003 CHECK contract) ══════════════
    {
        struct RangeCase {
            const char* what;
            QueryRow row;
            std::string fragment;
        };
        std::vector<RangeCase> cases;
        cases.push_back({"e=1", orbit_row(2, 1, 1e11, 1.0), "eccentricity"});
        cases.push_back({"e=-0.5", orbit_row(2, 1, 1e11, -0.5), "eccentricity"});
        cases.push_back({"a=0", orbit_row(2, 1, 0.0), "semi_major_axis"});
        cases.push_back({"a=-1", orbit_row(2, 1, -1.0), "semi_major_axis"});
        cases.push_back({"i=181", orbit_row(2, 1, 1e11, 0.1, 181.0), "inclination"});
        cases.push_back({"i=-1", orbit_row(2, 1, 1e11, 0.1, -1.0), "inclination"});
        cases.push_back({"node=360", orbit_row(2, 1, 1e11, 0.1, 5.0, 360.0), "lon_asc_node"});
        cases.push_back({"node=-0.5", orbit_row(2, 1, 1e11, 0.1, 5.0, -0.5), "lon_asc_node"});
        cases.push_back({"omega=360", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 360.0), "arg_periapsis"});
        cases.push_back({"omega=-1", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, -1.0), "arg_periapsis"});
        cases.push_back({"M0=360", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 50.0, 360.0), "mean_anomaly"});
        cases.push_back({"M0=-1", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 50.0, -1.0), "mean_anomaly"});
        cases.push_back({"epoch=-1", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 50.0, 200.0, -1), "epoch"});
        cases.push_back({"mu=0", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 50.0, 200.0, 0, 0.0), "mu"});
        cases.push_back({"mu=-1", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 50.0, 200.0, 0, -1.0), "mu"});
        cases.push_back({"a=NaN", orbit_row(2, 1,
                                            std::numeric_limits<double>::quiet_NaN()),
                         "not finite"});
        cases.push_back({"mu=NaN", orbit_row(2, 1, 1e11, 0.1, 5.0, 100.0, 50.0,
                                             200.0, 0,
                                             std::numeric_limits<double>::quiet_NaN()),
                         "mu"});
        for (const RangeCase& range_case : cases) {
            LoaderRun run = run_loader(standard_system_rows(),
                                       standard_body_rows(),
                                       {range_case.row});
            check(!run.report.success &&
                      contains(run.report.error, range_case.fragment) &&
                      contains(run.report.error, "body 2"),
                  std::string("LOAD-range-") + range_case.what + "-rejected");
        }
    }

    // ═══ LOAD: NULL, duplicate, drift rows and query failure ══════════════
    {
        QueryRow null_a = orbit_row(2, 1);
        null_a[2] = nul();
        LoaderRun null_run = run_loader(standard_system_rows(),
                                        standard_body_rows(), {null_a});
        check(!null_run.report.success &&
                  contains(null_run.report.error, "unreadable"),
              "LOAD-null-element-rejected");

        LoaderRun duplicate = run_loader(standard_system_rows(),
                                         standard_body_rows(),
                                         {orbit_row(2, 1), orbit_row(2, 1)});
        check(!duplicate.report.success &&
                  contains(duplicate.report.error, "duplicate orbit"),
              "LOAD-duplicate-orbit-rejected");

        LoaderRun zero_body = run_loader(standard_system_rows(),
                                         standard_body_rows(),
                                         {orbit_row(0, 1)});
        check(!zero_body.report.success, "LOAD-zero-body-id-rejected");

        QueryRow zero_parent = orbit_row(2, 1);
        zero_parent[1] = int_val(0);
        LoaderRun zero_parent_run = run_loader(standard_system_rows(),
                                               standard_body_rows(),
                                               {zero_parent});
        check(!zero_parent_run.report.success, "LOAD-zero-parent-id-rejected");

        LoaderRun bad_shape = run_loader(standard_system_rows(),
                                         standard_body_rows(),
                                         {QueryRow{int_val(2), int_val(1),
                                                   dbl(1e11)}});
        check(!bad_shape.report.success &&
                  contains(bad_shape.report.error, "unexpected shape"),
              "LOAD-row-shape-rejected");
    }

    // ═══ LOAD: orbits query failure propagates ════════════════════════════
    {
        FakeQuerySource source;
        source.expect("FROM body_types", standard_type_rows());
        source.expect("FROM systems", standard_system_rows());
        source.expect("FROM celestial_bodies", standard_body_rows());
        source.expect_failure("FROM orbits", "injected failure");
        kepler::sim::Universe universe;
        const auto report = kepler::server::load_universe(source, universe);
        check(!report.success && contains(report.error, "orbits query failed") &&
                  contains(report.error, "injected failure"),
              "LOAD-orbits-query-failure-actionable");
    }

    // ═══ LOAD: SELECT-only audit — the loader never activates at startup ══
    {
        LoaderRun run = run_loader(standard_system_rows(),
                                   standard_body_rows(),
                                   {orbit_row(2, 1), orbit_row(3, 1)});
        check(run.report.success, "LOAD-audit-load-success");
        check_eq(run.issued.size(), 4, "LOAD-audit-four-statements");
        bool all_select = true;
        for (const std::string& statement : run.issued) {
            if (contains(statement, "INSERT") || contains(statement, "UPDATE") ||
                contains(statement, "DELETE") || contains(statement, "CREATE") ||
                contains(statement, "DROP") || contains(statement, "ALTER") ||
                contains(statement, "SET ") ||
                statement.compare(0, 7, "SELECT ") != 0) {
                all_select = false;
            }
        }
        check(all_select, "LOAD-audit-select-only-no-activation");
    }

    // ═══ HIER: K1007-013 Phase 3 (REQ-013-006) — moon -> planet -> star ════
    // Hierarchical composition over the loaded active-orbit hierarchy:
    // chain construction, bit-exact composition identity against the
    // validated two-body propagator, high-eccentricity bounds, parent
    // motion, per-link epochs, repeatability, zero-moon-system and
    // deferred-parent startup handling, and a golden cross-check of the
    // committed 11 Com b / 11 Com-M01 elements.

    // ── HIER: chain construction over the loaded hierarchy ─────────────────
    {
        LoaderRun run = run_loader(hier_system_rows(), hier_body_rows(),
                                   hier_orbit_rows());
        check(run.report.success, "HIER-load-moon-universe-success");
        check_eq(run.report.counts.systems, 2, "HIER-load-two-systems");
        check_eq(run.report.counts.bodies, 7, "HIER-load-seven-bodies");
        check_eq(run.report.counts.orbits, 5, "HIER-load-five-orbits");

        // Moon 4 -> planet 2 -> star 1: two links bottom-up, anchor the star.
        std::vector<kepler::sim::KeplerElements> chain;
        std::uint64_t anchor = 0;
        std::string error;
        check(kepler::sim::build_orbit_chain(run.universe, 4, chain, anchor,
                                             error),
              std::string("HIER-chain-moon-built: ") + error);
        check_eq(chain.size(), 2, "HIER-chain-moon-two-links");
        check_eq(anchor, 1, "HIER-chain-moon-anchor-is-star");
        check(same_elements(chain[0], hier_elements(run.universe, 4)) &&
                  same_elements(chain[1], hier_elements(run.universe, 2)),
              "HIER-chain-moon-links-are-attached-elements-bottom-up");

        // Planet 2 -> star 1: single link, same anchor.
        chain.clear();
        anchor = 0;
        check(kepler::sim::build_orbit_chain(run.universe, 2, chain, anchor,
                                             error),
              std::string("HIER-chain-planet-built: ") + error);
        check_eq(chain.size(), 1, "HIER-chain-planet-one-link");
        check_eq(anchor, 1, "HIER-chain-planet-anchor-is-star");
        check(same_elements(chain[0], hier_elements(run.universe, 2)),
              "HIER-chain-planet-link-is-attached-elements");

        // Zero-moon system: planet 7 -> its own star 6 (system 2).
        chain.clear();
        anchor = 0;
        check(kepler::sim::build_orbit_chain(run.universe, 7, chain, anchor,
                                             error),
              std::string("HIER-chain-zeromoon-planet-built: ") + error);
        check_eq(chain.size(), 1, "HIER-chain-zeromoon-planet-one-link");
        check_eq(anchor, 6, "HIER-chain-zeromoon-anchor-is-own-star");

        // Fail closed: the star itself has no orbit; unknown bodies rejected.
        chain.clear();
        check(!kepler::sim::build_orbit_chain(run.universe, 1, chain, anchor,
                                              error) &&
                  contains(error, "no active orbit"),
              "HIER-chain-star-without-orbit-rejected");
        check(!kepler::sim::build_orbit_chain(run.universe, 99, chain, anchor,
                                              error) &&
                  contains(error, "99"),
              "HIER-chain-unknown-body-rejected");
    }

    // ── HIER: zero-moon-system startup (server handles moonless systems) ───
    {
        // The hier fixture's system 2 (ZeroMoon) is a complete system whose
        // planet has an orbit but zero moons: startup must accept it and
        // compose its positions normally.
        LoaderRun run = run_loader(hier_system_rows(), hier_body_rows(),
                                   hier_orbit_rows());
        check(run.report.success, "HIER-zeromoon-system-load-success");
        check_eq(run.universe.bodies_of_system(2).size(), 2,
                 "HIER-zeromoon-system-two-bodies");
        const kepler::sim::BodyInfo* planet7 = run.universe.find_body(7);
        check(planet7 != nullptr && planet7->orbit.has_value(),
              "HIER-zeromoon-planet-has-orbit");
        kepler::sim::Vec3d absolute;
        kepler::sim::Vec3d relative;
        std::string error;
        check(kepler::sim::absolute_body_position(run.universe, 7,
                                                  kUptimeGameUs, absolute,
                                                  error),
              std::string("HIER-zeromoon-planet-position: ") + error);
        check(kepler::sim::propagate_position(hier_elements(run.universe, 7),
                                              kUptimeGameUs, relative, error),
              "HIER-zeromoon-planet-relative-propagates");
        check(absolute.x == relative.x && absolute.y == relative.y &&
                  absolute.z == relative.z,
              "HIER-zeromoon-planet-single-link-identity");
    }

    // ── HIER: deferred-parent startup (moon under an orbitless planet) ─────
    // The two deferred circumbinary families and any future partial
    // activation produce moons whose parent planet has NO orbit row.
    // Startup (the loader) must accept them; the absolute system position
    // is NOT representable (the anchor planet has no position of its own)
    // and must fail closed with an actionable diagnostic.
    {
        std::vector<QueryRow> bodies = standard_body_rows(); // star 1, planets 2+3
        bodies.push_back(planet_body_row(4, 1, "moon"));
        LoaderRun run = run_loader(
            standard_system_rows(), std::move(bodies),
            {orbit_row(4, 2, 1.0e8, 0.01, 2.0, 30.0, 60.0, 90.0, 0, 5.0e16)});
        check(run.report.success, "HIER-deferred-parent-load-success");
        check_eq(run.report.counts.orbits, 1, "HIER-deferred-parent-one-orbit");

        // The chain is the single moon link; the anchor is the deferred planet.
        std::vector<kepler::sim::KeplerElements> chain;
        std::uint64_t anchor = 0;
        std::string error;
        check(kepler::sim::build_orbit_chain(run.universe, 4, chain, anchor,
                                             error),
              std::string("HIER-deferred-parent-chain-built: ") + error);
        check_eq(chain.size(), 1, "HIER-deferred-parent-chain-one-link");
        check_eq(anchor, 2, "HIER-deferred-parent-anchor-is-deferred-planet");

        // Absolute position fails closed; the output is untouched.
        kepler::sim::Vec3d position{1.0, 2.0, 3.0};
        check(!kepler::sim::absolute_body_position(run.universe, 4, 0, position,
                                                   error) &&
                  contains(error, "deferred") && contains(error, "2"),
              "HIER-deferred-parent-absolute-fails-closed-actionable");
        check(position.x == 1.0 && position.y == 2.0 && position.z == 3.0,
              "HIER-deferred-parent-output-untouched-on-failure");
    }

    // ── HIER: bit-exact composition identity vs the two-body propagator ────
    {
        LoaderRun run = run_loader(hier_system_rows(), hier_body_rows(),
                                   hier_orbit_rows());
        const kepler::sim::KeplerElements planet_el =
            hier_elements(run.universe, 2);
        const kepler::sim::KeplerElements moon4_el =
            hier_elements(run.universe, 4);
        const kepler::sim::KeplerElements moon5_el =
            hier_elements(run.universe, 5);
        const std::int64_t moon_period_us = static_cast<std::int64_t>(
            std::llround(orbital_period_seconds(moon4_el) * 1.0e6));
        const std::int64_t timestamps_us[] = {
            0,
            12'345,
            moon_period_us / 4,
            moon_period_us,
            moon_period_us * 3 + 7,
            kUptimeGameUs,
        };
        for (const std::int64_t t_us : timestamps_us) {
            const std::string tag = "t=" + std::to_string(t_us);
            kepler::sim::Vec3d planet_rel;
            kepler::sim::Vec3d moon4_rel;
            kepler::sim::Vec3d moon5_rel;
            std::string error;
            check(kepler::sim::propagate_position(planet_el, t_us, planet_rel,
                                                  error),
                  "HIER-identity-planet-propagates-" + tag);
            check(kepler::sim::propagate_position(moon4_el, t_us, moon4_rel,
                                                  error),
                  "HIER-identity-moon4-propagates-" + tag);
            check(kepler::sim::propagate_position(moon5_el, t_us, moon5_rel,
                                                  error),
                  "HIER-identity-moon5-propagates-" + tag);

            kepler::sim::Vec3d absolute2;
            kepler::sim::Vec3d absolute4;
            kepler::sim::Vec3d absolute5;
            check(kepler::sim::absolute_body_position(run.universe, 2, t_us,
                                                      absolute2, error),
                  "HIER-identity-planet-absolute-" + tag + ": " + error);
            check(kepler::sim::absolute_body_position(run.universe, 4, t_us,
                                                      absolute4, error),
                  "HIER-identity-moon4-absolute-" + tag + ": " + error);
            check(kepler::sim::absolute_body_position(run.universe, 5, t_us,
                                                      absolute5, error),
                  "HIER-identity-moon5-absolute-" + tag + ": " + error);

            // moon(t) = planet(t) + moon_focus_rel(t), bit-exactly
            // (bottom-up accumulation: own offset first, then the parent's;
            // IEEE addition is commutative, so the order is bit-stable).
            const kepler::sim::Vec3d expected4{
                planet_rel.x + moon4_rel.x, planet_rel.y + moon4_rel.y,
                planet_rel.z + moon4_rel.z};
            check(absolute4.x == expected4.x && absolute4.y == expected4.y &&
                      absolute4.z == expected4.z,
                  "HIER-identity-moon4-bitexact-composition-" + tag);
            const kepler::sim::Vec3d expected5{
                planet_rel.x + moon5_rel.x, planet_rel.y + moon5_rel.y,
                planet_rel.z + moon5_rel.z};
            check(absolute5.x == expected5.x && absolute5.y == expected5.y &&
                      absolute5.z == expected5.z,
                  "HIER-identity-moon5-bitexact-composition-" + tag);
            // Single-link planet: the composition IS the plain propagation.
            check(absolute2.x == planet_rel.x && absolute2.y == planet_rel.y &&
                      absolute2.z == planet_rel.z,
                  "HIER-identity-planet-single-link-" + tag);

            // Triangle bounds on the composed position.
            const double np = vec_norm(planet_rel);
            const double nm = vec_norm(moon4_rel);
            const double na = vec_norm(absolute4);
            const double tol = 1e-9 * (np + nm) + 1e-3;
            check(na <= np + nm + tol && na >= std::fabs(np - nm) - tol,
                  "HIER-identity-moon4-triangle-bounds-" + tag);
        }
    }

    // ── HIER: per-link epochs (each link propagates from its OWN epoch) ────
    {
        std::vector<QueryRow> orbits = hier_orbit_rows();
        // Moon 4 gets its own epoch (5e8 us); the planet keeps epoch 0.
        orbits[2] = orbit_row(4, 2, 1.0e8, 0.05, 5.0, 100.0, 50.0, 200.0,
                              500'000'000LL, 1.0e16);
        LoaderRun run = run_loader(hier_system_rows(), hier_body_rows(),
                                   std::move(orbits));
        check(run.report.success, "HIER-epoch-load-success");

        std::vector<kepler::sim::KeplerElements> chain;
        std::uint64_t anchor = 0;
        std::string error;
        check(kepler::sim::build_orbit_chain(run.universe, 4, chain, anchor,
                                             error),
              std::string("HIER-epoch-chain-built: ") + error);
        check(chain.size() == 2 && chain[0].epoch_game_us == 500'000'000 &&
                  chain[1].epoch_game_us == 0,
              "HIER-epoch-chain-carries-per-link-epochs");

        // t = 6e8 us: past the moon's epoch. The composition must equal the
        // per-link propagation at each link's OWN epoch, bit-exactly. (An
        // implementation sharing one epoch across links would disagree.)
        const std::int64_t t_us = 600'000'000;
        kepler::sim::Vec3d planet_rel;
        kepler::sim::Vec3d moon4_rel;
        kepler::sim::Vec3d absolute;
        check(kepler::sim::propagate_position(
                  hier_elements(run.universe, 2), t_us, planet_rel, error),
              "HIER-epoch-planet-propagates");
        check(kepler::sim::propagate_position(
                  hier_elements(run.universe, 4), t_us, moon4_rel, error),
              "HIER-epoch-moon-propagates");
        check(kepler::sim::absolute_body_position(run.universe, 4, t_us,
                                                  absolute, error),
              std::string("HIER-epoch-moon-absolute: ") + error);
        check(absolute.x == planet_rel.x + moon4_rel.x &&
                  absolute.y == planet_rel.y + moon4_rel.y &&
                  absolute.z == planet_rel.z + moon4_rel.z,
              "HIER-epoch-bitexact-per-link-epoch-composition");
    }

    // ── HIER: high-eccentricity bounds (no circular-only shortcut) ─────────
    {
        // Fixture: planet 2 (a = 1e11 m, e = 0.1) with a HIGH-eccentricity
        // moon 4 (a = 1e8 m, e = 0.9; V003 allows 0 <= e < 1).
        std::vector<QueryRow> bodies = {planet_body_row(1, 1, "star"),
                                        planet_body_row(2, 1, "planet"),
                                        planet_body_row(4, 1, "moon")};
        std::vector<QueryRow> orbits = {
            orbit_row(2, 1),
            orbit_row(4, 2, 1.0e8, 0.9, 5.0, 100.0, 50.0, 200.0, 0, 1.0e16)};
        LoaderRun run = run_loader(standard_system_rows(), std::move(bodies),
                                   std::move(orbits));
        check(run.report.success, "HIER-high-ecc-load-success");

        const kepler::sim::KeplerElements moon_el =
            hier_elements(run.universe, 4);
        const kepler::sim::KeplerElements planet_el =
            hier_elements(run.universe, 2);
        const double a_m = moon_el.semi_major_axis_m;
        const double e_m = moon_el.eccentricity;

        // Exact periapsis/apoapsis times: M(t) = 0 and M(t) = pi (mod 2pi).
        const double period_s = orbital_period_seconds(moon_el);
        const double m0_rad =
            moon_el.mean_anomaly_at_epoch_deg * kRefPi / 180.0;
        const double mean_motion = 2.0 * kRefPi / period_s;
        const auto time_at_mean_anomaly = [&](double target_rad) {
            double dt =
                std::fmod(target_rad - m0_rad, 2.0 * kRefPi) / mean_motion;
            if (dt < 0.0) {
                dt += 2.0 * kRefPi / mean_motion;
            }
            return static_cast<std::int64_t>(std::llround(dt * 1.0e6));
        };
        const std::int64_t t_peri = time_at_mean_anomaly(0.0);
        const std::int64_t t_apo = time_at_mean_anomaly(kRefPi);

        const std::int64_t samples_us[] = {t_peri, t_apo, 12'345,
                                           kUptimeGameUs};
        for (const std::int64_t t_us : samples_us) {
            const std::string tag = "t=" + std::to_string(t_us);
            kepler::sim::Vec3d moon_rel;
            kepler::sim::Vec3d planet_rel;
            kepler::sim::Vec3d absolute;
            std::string error;
            check(kepler::sim::propagate_position(moon_el, t_us, moon_rel,
                                                  error),
                  "HIER-high-ecc-moon-propagates-" + tag);
            check(kepler::sim::propagate_position(planet_el, t_us, planet_rel,
                                                  error),
                  "HIER-high-ecc-planet-propagates-" + tag);
            check(kepler::sim::absolute_body_position(run.universe, 4, t_us,
                                                      absolute, error),
                  "HIER-high-ecc-moon-absolute-" + tag + ": " + error);

            // Focus-relative radius band: a(1-e) <= |r| <= a(1+e).
            const double nm = vec_norm(moon_rel);
            check(nm >= a_m * (1.0 - e_m) * (1.0 - 1e-9) &&
                      nm <= a_m * (1.0 + e_m) * (1.0 + 1e-9),
                  "HIER-high-ecc-moon-radius-band-" + tag);
            // Exact periapsis/apoapsis distances at their exact times: a
            // circular-only implementation cannot reproduce both.
            if (t_us == t_peri) {
                check_close(nm, a_m * (1.0 - e_m), 1e-8,
                            "HIER-high-ecc-periapsis-exact");
            }
            if (t_us == t_apo) {
                check_close(nm, a_m * (1.0 + e_m), 1e-8,
                            "HIER-high-ecc-apoapsis-exact");
            }
            // Composed: the moon stays inside the planet's eccentric band
            // (offset from the planet equals the focus-relative position).
            const kepler::sim::Vec3d from_planet{absolute.x - planet_rel.x,
                                                 absolute.y - planet_rel.y,
                                                 absolute.z - planet_rel.z};
            check_close(vec_norm(from_planet), nm, 1e-9,
                        "HIER-high-ecc-composed-offset-equals-relative-" + tag);
            // Triangle bounds on the composed position.
            const double np = vec_norm(planet_rel);
            const double na = vec_norm(absolute);
            const double tol = 1e-9 * (np + nm) + 1e-3;
            check(na <= np + nm + tol && na >= std::fabs(np - nm) - tol,
                  "HIER-high-ecc-triangle-bounds-" + tag);
        }
    }

    // ── HIER: parent motion — the moon carries the planet's displacement ───
    {
        LoaderRun run = run_loader(hier_system_rows(), hier_body_rows(),
                                   hier_orbit_rows());
        const kepler::sim::KeplerElements planet_el =
            hier_elements(run.universe, 2);
        const kepler::sim::KeplerElements moon4_el =
            hier_elements(run.universe, 4);
        const double moon_period_us_d =
            orbital_period_seconds(moon4_el) * 1.0e6;
        const std::int64_t t0 = 0;
        const std::int64_t t1 =
            static_cast<std::int64_t>(std::llround(moon_period_us_d));
        const double a_m = moon4_el.semi_major_axis_m;

        kepler::sim::Vec3d abs0;
        kepler::sim::Vec3d abs1;
        kepler::sim::Vec3d p0;
        kepler::sim::Vec3d p1;
        kepler::sim::Vec3d m0;
        kepler::sim::Vec3d m1;
        std::string error;
        check(kepler::sim::absolute_body_position(run.universe, 4, t0, abs0,
                                                  error),
              "HIER-parent-motion-abs-t0");
        check(kepler::sim::absolute_body_position(run.universe, 4, t1, abs1,
                                                  error),
              "HIER-parent-motion-abs-t1");
        check(kepler::sim::propagate_position(planet_el, t0, p0, error) &&
                  kepler::sim::propagate_position(planet_el, t1, p1, error),
              "HIER-parent-motion-planet-propagates");
        check(kepler::sim::propagate_position(moon4_el, t0, m0, error) &&
                  kepler::sim::propagate_position(moon4_el, t1, m1, error),
              "HIER-parent-motion-moon-propagates");

        // After one full moon period the focus-relative offset returns to
        // itself (within solver/floating-point tolerance).
        const kepler::sim::Vec3d dmoon{m1.x - m0.x, m1.y - m0.y, m1.z - m0.z};
        check(vec_norm(dmoon) <= 1e-9 * a_m,
              "HIER-parent-motion-relative-returns-after-one-period");

        // The parent genuinely moved over that interval (non-vacuous).
        const kepler::sim::Vec3d dplanet{p1.x - p0.x, p1.y - p0.y,
                                         p1.z - p0.z};
        const double planet_move = vec_norm(dplanet);
        check(planet_move >= 1e-3 * planet_el.semi_major_axis_m,
              "HIER-parent-motion-parent-moved");

        // The moon's ABSOLUTE displacement equals the parent's displacement:
        // the moon is carried by the planet's motion. A focus-relative-only
        // implementation would be off by the whole parent displacement.
        const kepler::sim::Vec3d dabs{abs1.x - abs0.x, abs1.y - abs0.y,
                                      abs1.z - abs0.z};
        const kepler::sim::Vec3d residual{dabs.x - dplanet.x,
                                          dabs.y - dplanet.y,
                                          dabs.z - dplanet.z};
        check(vec_norm(residual) <= 1e-6 * planet_move + 1e-3,
              "HIER-parent-motion-displacement-carries-planet");

        // The moon stays inside the planet's eccentric band at all times
        // (it orbits the MOVING planet, not the star).
        for (int i = 0; i <= 16; ++i) {
            const std::int64_t t = static_cast<std::int64_t>(
                moon_period_us_d * 2.0 * static_cast<double>(i) / 16.0);
            kepler::sim::Vec3d absolute;
            kepler::sim::Vec3d planet_rel;
            check(kepler::sim::absolute_body_position(run.universe, 4, t,
                                                      absolute, error) &&
                      kepler::sim::propagate_position(planet_el, t, planet_rel,
                                                      error),
                  "HIER-parent-motion-sample-" + std::to_string(i));
            const kepler::sim::Vec3d offset{absolute.x - planet_rel.x,
                                            absolute.y - planet_rel.y,
                                            absolute.z - planet_rel.z};
            check(vec_norm(offset) <=
                      a_m * (1.0 + moon4_el.eccentricity) * (1.0 + 1e-9),
                  "HIER-parent-motion-moon-near-planet-sample-" +
                      std::to_string(i));
        }
    }

    // ── HIER: repeatability — same inputs, bit-identical outputs ───────────
    {
        LoaderRun run1 = run_loader(hier_system_rows(), hier_body_rows(),
                                    hier_orbit_rows());
        kepler::sim::Vec3d first;
        std::string error;
        check(kepler::sim::absolute_body_position(run1.universe, 4,
                                                  kUptimeGameUs, first, error),
              "HIER-repeat-first-compute");

        // Same universe, recomputed: bit-identical (memcmp covers signed
        // zeros, which == would conflate).
        kepler::sim::Vec3d second;
        check(kepler::sim::absolute_body_position(run1.universe, 4,
                                                  kUptimeGameUs, second,
                                                  error),
              "HIER-repeat-second-compute");
        check(std::memcmp(&first, &second, sizeof(kepler::sim::Vec3d)) == 0,
              "HIER-repeat-same-universe-bit-identical");

        // Fresh load from identical rows: bit-identical across loads.
        LoaderRun run2 = run_loader(hier_system_rows(), hier_body_rows(),
                                    hier_orbit_rows());
        kepler::sim::Vec3d third;
        check(kepler::sim::absolute_body_position(run2.universe, 4,
                                                  kUptimeGameUs, third, error),
              "HIER-repeat-fresh-load-compute");
        check(std::memcmp(&first, &third, sizeof(kepler::sim::Vec3d)) == 0,
              "HIER-repeat-across-loads-bit-identical");
    }

    // ── GOLD: the committed 11 Com b / 11 Com-M01 pair (real elements) ─────
    // Bit-exact agreement of the hierarchical composition with the K1007-008
    // §3 reference operation order applied per link and hand-composed
    // (planet offset + moon offset). Both links carry epoch 0, the case the
    // reference replica expresses exactly.
    {
        std::vector<QueryRow> bodies = {planet_body_row(3, 1, "star"),
                                        planet_body_row(4, 1, "planet"),
                                        planet_body_row(401, 1, "moon")};
        std::vector<QueryRow> orbits = {
            orbit_row(4, 3, kHier11Com.planet.semi_major_axis_m,
                      kHier11Com.planet.eccentricity,
                      kHier11Com.planet.inclination_deg,
                      kHier11Com.planet.lon_asc_node_deg,
                      kHier11Com.planet.arg_periapsis_deg,
                      kHier11Com.planet.mean_anomaly_at_epoch_deg,
                      kHier11Com.planet.epoch_game_us,
                      kHier11Com.planet.mu_m3_s2),
            orbit_row(401, 4, kHier11Com.moon.semi_major_axis_m,
                      kHier11Com.moon.eccentricity,
                      kHier11Com.moon.inclination_deg,
                      kHier11Com.moon.lon_asc_node_deg,
                      kHier11Com.moon.arg_periapsis_deg,
                      kHier11Com.moon.mean_anomaly_at_epoch_deg,
                      kHier11Com.moon.epoch_game_us,
                      kHier11Com.moon.mu_m3_s2)};
        LoaderRun run = run_loader(standard_system_rows(), std::move(bodies),
                                   std::move(orbits));
        check(run.report.success, "HIER-gold-load-success");
        check_eq(run.report.counts.orbits, 2, "HIER-gold-two-orbits");

        const RefElements planet_ref{
            kHier11Com.planet.semi_major_axis_m,
            kHier11Com.planet.eccentricity,
            kHier11Com.planet.inclination_deg,
            kHier11Com.planet.lon_asc_node_deg,
            kHier11Com.planet.arg_periapsis_deg,
            kHier11Com.planet.mean_anomaly_at_epoch_deg,
            kHier11Com.planet.epoch_game_us,
            kHier11Com.planet.mu_m3_s2};
        const RefElements moon_ref{
            kHier11Com.moon.semi_major_axis_m, kHier11Com.moon.eccentricity,
            kHier11Com.moon.inclination_deg, kHier11Com.moon.lon_asc_node_deg,
            kHier11Com.moon.arg_periapsis_deg,
            kHier11Com.moon.mean_anomaly_at_epoch_deg,
            kHier11Com.moon.epoch_game_us, kHier11Com.moon.mu_m3_s2};

        const double moon_period_us =
            orbital_period_seconds(kHier11Com.moon) * 1.0e6;
        const std::int64_t timestamps_us[] = {
            0,
            static_cast<std::int64_t>(std::llround(moon_period_us * 0.25)),
            static_cast<std::int64_t>(std::llround(moon_period_us * 0.5)),
            static_cast<std::int64_t>(std::llround(moon_period_us)),
            static_cast<std::int64_t>(std::llround(moon_period_us * 2.37)),
            kUptimeGameUs,
        };
        for (const std::int64_t t_us : timestamps_us) {
            const std::string tag = "t=" + std::to_string(t_us);
            const RefVec3 planet_expected = ref_star_position(
                planet_ref, static_cast<double>(t_us) / 1.0e6);
            const RefVec3 moon_expected = ref_star_position(
                moon_ref, static_cast<double>(t_us) / 1.0e6);

            kepler::sim::Vec3d absolute_moon;
            kepler::sim::Vec3d absolute_planet;
            kepler::sim::Vec3d planet_rel;
            kepler::sim::Vec3d moon_rel;
            std::string error;
            check(kepler::sim::absolute_body_position(run.universe, 401, t_us,
                                                      absolute_moon, error),
                  "HIER-gold-moon-absolute-" + tag + ": " + error);
            check(kepler::sim::absolute_body_position(run.universe, 4, t_us,
                                                      absolute_planet, error),
                  "HIER-gold-planet-absolute-" + tag + ": " + error);
            check(kepler::sim::propagate_position(kHier11Com.planet, t_us,
                                                  planet_rel, error) &&
                      kepler::sim::propagate_position(kHier11Com.moon, t_us,
                                                      moon_rel, error),
                  "HIER-gold-links-propagate-" + tag);

            // Bit-exact hand-composed reference: planet + moon offsets.
            check(absolute_moon.x == planet_expected.x + moon_expected.x &&
                      absolute_moon.y == planet_expected.y + moon_expected.y &&
                      absolute_moon.z == planet_expected.z + moon_expected.z,
                  "HIER-gold-moon-bitexact-hand-composed-" + tag);
            check(absolute_planet.x == planet_expected.x &&
                      absolute_planet.y == planet_expected.y &&
                      absolute_planet.z == planet_expected.z,
                  "HIER-gold-planet-bitexact-" + tag);

            // Radius bands on each link (GOLD pattern) and triangle bounds
            // on the composition.
            const double np = vec_norm(planet_rel);
            const double nm = vec_norm(moon_rel);
            const double na = vec_norm(absolute_moon);
            const double a_p = kHier11Com.planet.semi_major_axis_m;
            const double e_p = kHier11Com.planet.eccentricity;
            const double a_m = kHier11Com.moon.semi_major_axis_m;
            const double e_m = kHier11Com.moon.eccentricity;
            check(np >= a_p * (1.0 - e_p) * (1.0 - 1e-9) &&
                      np <= a_p * (1.0 + e_p) * (1.0 + 1e-9),
                  "HIER-gold-planet-radius-band-" + tag);
            check(nm >= a_m * (1.0 - e_m) * (1.0 - 1e-9) &&
                      nm <= a_m * (1.0 + e_m) * (1.0 + 1e-9),
                  "HIER-gold-moon-radius-band-" + tag);
            const double tol = 1e-9 * (np + nm) + 1e-3;
            check(na <= np + nm + tol && na >= std::fabs(np - nm) - tol,
                  "HIER-gold-triangle-bounds-" + tag);
            check(std::isfinite(absolute_moon.x) &&
                      std::isfinite(absolute_moon.y) &&
                      std::isfinite(absolute_moon.z),
                  "HIER-gold-finite-" + tag);
        }
    }

    // ── K1007-014B: barycenter is a valid system-frame orbit-chain anchor ──
    {
        kepler::sim::Universe universe;
        kepler::sim::SystemInfo system;
        system.system_id = 1;
        system.internal_designation = "SYN-0000102";
        system.position_quality = "unknown";
        check(universe.add_system(system), "BINARY-add-system");

        kepler::sim::BodyInfo barycenter;
        barycenter.body_id = 10;
        barycenter.system_id = 1;
        barycenter.type_key = "barycenter";
        barycenter.mass_kg = 2.0e30;
        barycenter.mass_quality = "generated";
        barycenter.radius_quality = "unknown";
        check(universe.add_body(barycenter), "BINARY-add-barycenter");

        kepler::sim::BodyInfo star;
        star.body_id = 11;
        star.system_id = 1;
        star.type_key = "star";
        star.mass_kg = 1.0e30;
        star.mass_quality = "generated";
        star.radius_quality = "generated";
        check(universe.add_body(star), "BINARY-add-star");

        kepler::sim::BodyInfo planet;
        planet.body_id = 12;
        planet.system_id = 1;
        planet.type_key = "planet";
        planet.mass_kg = 5.0e24;
        planet.mass_quality = "generated";
        planet.radius_quality = "generated";
        check(universe.add_body(planet), "BINARY-add-planet");

        check(universe.set_orbit(
                  11, kepler::sim::OrbitInfo{10, 1.0e10, 0.1, 0.0, 0.0,
                                             0.0, 45.0, 0, 1.0e20}),
              "BINARY-attach-star-orbit");
        check(universe.set_orbit(
                  12, kepler::sim::OrbitInfo{11, 1.5e11, 0.02, 1.0, 10.0,
                                             20.0, 90.0, 0, 6.7e19}),
              "BINARY-attach-planet-orbit");
        universe.finalize();

        std::vector<kepler::sim::KeplerElements> chain;
        std::uint64_t anchor = 0;
        std::string error;
        check(kepler::sim::build_orbit_chain(universe, 12, chain, anchor,
                                             error),
              std::string("BINARY-chain-built: ") + error);
        check(chain.size() == 2, "BINARY-planet-two-orbit-links");
        check(anchor == 10, "BINARY-chain-anchors-at-barycenter");
        kepler::sim::Vec3d absolute{};
        check(kepler::sim::absolute_body_position(universe, 12,
                                                 63'198'000'000'000LL,
                                                 absolute, error),
              std::string("BINARY-absolute-position-succeeds: ") + error);
        check(std::isfinite(absolute.x) && std::isfinite(absolute.y) &&
                  std::isfinite(absolute.z),
              "BINARY-absolute-position-finite");
    }

    std::cout << "kepler_validation_server_orbits: "
              << (g_checks - g_failures) << "/" << g_checks
              << " checks passed\n";
    return g_failures == 0 ? 0 : 1;
}
