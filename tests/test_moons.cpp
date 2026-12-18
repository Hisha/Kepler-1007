// K1007-013: deterministic moon-population validation test (REQ-013-007,
// pure/offline subset). CTest name: kepler_validation_moons. ALWAYS
// registered; NO database, NO network, NO SDK, NO environment dependency —
// the pure core (src/moons/) is exercised over in-memory fixtures only.
//
// Coverage (design of record: moon-generation-policy.md):
//   - config validation negatives + config identity sensitivity;
//   - constants fail-closed validation;
//   - every skip reason code with gate precedence;
//   - forced candidate drop (margin [1,1] apoapsis trap) + positive
//     control, and the trim path;
//   - count bounds (rocky <= 2, giant <= 20), rocky-vs-giant scaling;
//   - physical invariants for every generated moon (Roche periapsis,
//     Hill outer limit, sibling non-crossing, mass/radius sanity,
//     element bounds, mu/period coherence, epoch inheritance);
//   - warning order + assumed-radius tier;
//   - NaN/invalid inputs;
//   - determinism: double run, shuffled inputs, changed config/seed,
//     changed inputs; moon_seed uniqueness; naming contract;
//   - empty-population golden batch hash.
//
// All checks are explicit result inspections (no assert) and remain
// active in Release.

#include "moons/config.hpp"
#include "moons/moon_plan.hpp"

#include "catalog/sha256.hpp"
#include "generation/orbital_math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <string>
#include <vector>

namespace {

using namespace kepler::moons;

int g_checks = 0;
int g_failures = 0;

void report(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

#define CHECK(cond) report(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) report(static_cast<bool>(cond), msg)

// Seeded game_constants values (V001) — the pure core receives them
// injected; the fixtures mirror the seeded table exactly.
constexpr double kG = 6.6743e-11;
constexpr double kEarthMass = 5.9722e24;
constexpr double kSolarMass = 1.98847e30;
constexpr double kEarthRadius = 6.371e6;
constexpr double kAU = 1.495978707e11;
constexpr double kFourThirdsPi = 4.0 * kepler::generation::kPi / 3.0;

// Golden batch hash of an EMPTY population: sha256 of the batch header
// "k1007-moon-batch-v1\n" alone (policy §6).
constexpr const char* kEmptyBatchHash =
    "d61ecbef6fc1333c3968905f63d5b14744835aae7620043b5a6149731b893665";

MoonConstants test_constants() {
    MoonConstants c;
    c.gravitational_constant_m3_kg1_s2 = kG;
    c.earth_mass_kg = kEarthMass;
    return c;
}

std::int64_t test_epoch() { return 1'700'000'000'000'000; }

MoonPlanetInput make_planet(
    const std::string& system, const std::string& planet,
    double a_m, double ecc, double mass_kg, bool has_radius,
    double radius_m, bool has_host_mass, double host_mass_kg,
    bool single_star = true, bool has_orbit = true) {
    MoonPlanetInput in;
    in.system_designation = system;
    in.planet_designation = planet;
    in.has_active_orbit = has_orbit;
    in.has_planet_mass = true;
    in.planet_mass_kg = mass_kg;
    in.has_planet_radius = has_radius;
    in.planet_radius_m = radius_m;
    in.has_host_mass = has_host_mass;
    in.host_mass_kg = host_mass_kg;
    in.parent_is_single_star = single_star;
    in.semi_major_axis_m = a_m;
    in.eccentricity = ecc;
    in.mu_m3_s2 = has_host_mass ? kG * (host_mass_kg + mass_kg) : 0.0;
    in.epoch_game_us = test_epoch();
    return in;
}

MoonPlanetInput earth_like(const std::string& planet) {
    return make_planet("TESTSYS", planet, 1.0 * kAU, 0.0167, kEarthMass,
                       true, kEarthRadius, true, kSolarMass);
}

MoonPlanetInput jupiter_like(const std::string& planet) {
    return make_planet("TESTSYS", planet, 5.2 * kAU, 0.0489, 1.8982e27,
                       true, 6.9911e7, true, kSolarMass);
}

// Recompute helpers mirroring the policy formulas (same platform => the
// same correctly-rounded operations; tight tolerances, not bit equality,
// because the operation order inside the core is an implementation
// detail the test must not over-fit).
double hill_radius_of(const MoonPlanetInput& in) {
    return in.semi_major_axis_m * (1.0 - in.eccentricity) *
           std::cbrt(in.planet_mass_kg / (3.0 * in.host_mass_kg));
}

double assumed_planet_radius(const MoonPlanetInput& in) {
    const double density =
        in.planet_mass_kg / kEarthMass >= 100.0 ? 1300.0 : 5500.0;
    return std::cbrt(3.0 * in.planet_mass_kg / (kFourThirdsPi * density));
}

double moon_density_for(const MoonPlanetInput& in) {
    return in.planet_mass_kg / kEarthMass >= 20.0 ? 1800.0 : 3000.0;
}

double roche_min_periapsis(const MoonPlanetInput& in) {
    const double r_eff = in.has_planet_radius ? in.planet_radius_m
                                              : assumed_planet_radius(in);
    const double rho_p =
        in.planet_mass_kg /
        (kFourThirdsPi * r_eff * r_eff * r_eff);
    return 1.25 * 2.456 * r_eff * std::cbrt(rho_p / moon_density_for(in));
}

bool near(double a, double b, double rel_tol = 1.0e-12) {
    const double scale = std::max(std::fabs(a), std::fabs(b));
    return scale == 0.0 || std::fabs(a - b) <= rel_tol * scale;
}

// ═══════════════════════════════════════════════════════════════════════
// Config validation and identity
// ═══════════════════════════════════════════════════════════════════════
void test_config() {
    MoonConfig config;
    std::string error;
    CHECK_MSG(config.validate(error), "default config must validate: " + error);

    auto rejected = [](const std::string& what,
                       std::function<void(MoonConfig&)> mutate) {
        MoonConfig c;
        mutate(c);
        std::string err;
        const bool ok = c.validate(err);
        CHECK_MSG(!ok, "config must be rejected: " + what);
    };
    rejected("empty generator key",
             [](MoonConfig& c) { c.generator_key.clear(); });
    rejected("empty algorithm version",
             [](MoonConfig& c) { c.algorithm_version.clear(); });
    rejected("hill fraction out of range",
             [](MoonConfig& c) { c.hill_outer_fraction = 0.6; });
    rejected("roche clearance below 1",
             [](MoonConfig& c) { c.roche_clearance_factor = 0.5; });
    rejected("spacing below non-crossing bound",
             [](MoonConfig& c) {
                 c.sibling_spacing_factor = 1.05;
             });
    rejected("eccentricity out of range",
             [](MoonConfig& c) { c.max_eccentricity = 1.0; });
    rejected("inclination out of range",
             [](MoonConfig& c) { c.max_inclination_deg = 181.0; });
    rejected("anchor margins inverted",
             [](MoonConfig& c) {
                 c.outer_anchor_margin_min = 1.3;
                 c.outer_anchor_margin_max = 1.2;
             });
    rejected("q bands misordered",
             [](MoonConfig& c) {
                 c.regular_q_min = 3.0e-4;
                 c.regular_q_max = 1.0e-8;
             });
    rejected("negative density",
             [](MoonConfig& c) { c.icy_moon_density = -1.0; });
    rejected("empty bands",
             [](MoonConfig& c) { c.bands.clear(); });
    rejected("probabilities not summing to 1",
             [](MoonConfig& c) {
                 c.bands[0].probabilities = {0.5, 0.2};
             });
    rejected("band cap above assignment limit",
             [](MoonConfig& c) { c.bands[0].max_moons = 21; });
    rejected("overlapping band windows",
             [](MoonConfig& c) {
                 c.bands[1].min_mass_earth = 1.0; // overlaps rocky [0,2)
             });
    rejected("icy threshold non-positive",
             [](MoonConfig& c) { c.icy_moon_threshold_earth = 0.0; });

    // Config identity: deterministic and sensitive to every class of knob.
    const std::string id0 = config.config_identity();
    CHECK_MSG(id0 == config.config_identity(),
              "config identity must be deterministic");
    CHECK_MSG(id0.size() == 64, "config identity must be 64 hex chars");

    MoonConfig seed_changed = config;
    seed_changed.seed += 1;
    CHECK_MSG(seed_changed.config_identity() != id0,
              "seed change must change config identity");

    MoonConfig spacing_changed = config;
    spacing_changed.sibling_spacing_factor = 1.5;
    CHECK_MSG(spacing_changed.config_identity() != id0,
              "spacing change must change config identity");

    MoonConfig prob_changed = config;
    prob_changed.bands[0].probabilities[0] = 0.71;
    prob_changed.bands[0].probabilities[1] = 0.19;
    CHECK_MSG(prob_changed.config_identity() != id0,
              "probability change must change config identity");

    MoonConfig threshold_changed = config;
    threshold_changed.icy_moon_threshold_earth = 25.0;
    CHECK_MSG(threshold_changed.config_identity() != id0,
              "icy threshold change must change config identity");

    MoonConfig version_changed = config;
    version_changed.algorithm_version = "0.1.1";
    CHECK_MSG(version_changed.config_identity() != id0,
              "algorithm version change must change config identity");
}

// ═══════════════════════════════════════════════════════════════════════
// Constants and input-shape fail-closed paths
// ═══════════════════════════════════════════════════════════════════════
void test_constants_and_shapes() {
    MoonConfig config;
    MoonConstants constants = test_constants();
    MoonPopulationResult result;
    std::string error;
    const std::vector<MoonPlanetInput> one = {earth_like("b")};

    MoonConstants bad_g = constants;
    bad_g.gravitational_constant_m3_kg1_s2 = 0.0;
    CHECK(!generate_moon_population(one, config, bad_g, result, error));

    MoonConstants nan_g = constants;
    nan_g.gravitational_constant_m3_kg1_s2 =
        std::numeric_limits<double>::quiet_NaN();
    CHECK(!generate_moon_population(one, config, nan_g, result, error));

    MoonConstants bad_em = constants;
    bad_em.earth_mass_kg = -1.0;
    CHECK(!generate_moon_population(one, config, bad_em, result, error));

    // Duplicate planet identity fails closed.
    const std::vector<MoonPlanetInput> dup = {earth_like("b"),
                                              earth_like("b")};
    CHECK(!generate_moon_population(dup, config, constants, result, error));

    // Empty designations fail closed.
    MoonPlanetInput empty_sys = earth_like("b");
    empty_sys.system_designation.clear();
    const std::vector<MoonPlanetInput> one_empty = {empty_sys};
    CHECK(!generate_moon_population(one_empty, config, constants, result,
                                    error));

    // Empty population: valid, deterministic golden batch hash.
    const std::vector<MoonPlanetInput> none;
    CHECK_MSG(generate_moon_population(none, config, constants, result,
                                       error),
              "empty population must succeed");
    CHECK_MSG(result.outcomes.empty(), "empty population has no outcomes");
    CHECK_MSG(result.batch_hash == kEmptyBatchHash,
              "empty-population batch hash must equal the golden header "
              "hash");
    CHECK_MSG(result.config_identity == config.config_identity(),
              "result must carry the config identity");
    CHECK_MSG(result.seed == config.seed, "result must carry the seed");
}

// ═══════════════════════════════════════════════════════════════════════
// Skip reason codes and gate precedence
// ═══════════════════════════════════════════════════════════════════════
std::string reason_of(const MoonPopulationResult& result,
                      const std::string& planet) {
    for (const PlanetMoonOutcome& o : result.outcomes) {
        if (o.planet_designation == planet) {
            return o.reason_code;
        }
    }
    return "<missing>";
}

void test_skip_reasons() {
    MoonConfig config;
    MoonConstants constants = test_constants();
    MoonPopulationResult result;
    std::string error;

    std::vector<MoonPlanetInput> planets;
    // Gate precedence: no active orbit wins over every other defect.
    {
        MoonPlanetInput in = earth_like("deferred");
        in.has_active_orbit = false;
        in.has_planet_mass = false;
        in.has_host_mass = false;
        in.parent_is_single_star = false;
        planets.push_back(in);
    }
    planets.push_back(make_planet("TESTSYS", "nomass", 1.0 * kAU, 0.01,
                                  0.0, true, kEarthRadius, true,
                                  kSolarMass)); // mass 0 => unavailable
    planets.push_back(make_planet("TESTSYS", "nohost", 1.0 * kAU, 0.01,
                                  kEarthMass, true, kEarthRadius, false,
                                  0.0));
    planets.push_back(make_planet("TESTSYS", "binary", 1.0 * kAU, 0.01,
                                  kEarthMass, true, kEarthRadius, true,
                                  kSolarMass,
                                  /*single_star=*/false));
    {
        MoonPlanetInput in = earth_like("badecc");
        in.eccentricity = 1.5;
        planets.push_back(in);
    }
    {
        MoonPlanetInput in = earth_like("badmu");
        in.mu_m3_s2 = std::numeric_limits<double>::quiet_NaN();
        planets.push_back(in);
    }
    {
        MoonPlanetInput in = earth_like("badepoch");
        in.epoch_game_us = -1;
        planets.push_back(in);
    }
    {
        MoonPlanetInput in = earth_like("nanmass");
        in.planet_mass_kg = std::numeric_limits<double>::quiet_NaN();
        planets.push_back(in);
    }
    {
        MoonPlanetInput in = earth_like("nanhost");
        in.host_mass_kg = std::numeric_limits<double>::quiet_NaN();
        planets.push_back(in);
    }
    // Close-in Earth: Hill sphere cannot clear the Roche limit.
    planets.push_back(make_planet("TESTSYS", "closein", 0.02 * kAU, 0.01,
                                  kEarthMass, true, kEarthRadius, true,
                                  kSolarMass));
    // Tiny dense planet close to its star: the outer Hill limit cannot
    // clear the Roche limit => structural skip.
    planets.push_back(make_planet("TESTSYS", "tinyplanet", 0.02 * kAU, 0.01,
                                  1.0e20, true, 1.0e5, true, kSolarMass));

    CHECK_MSG(generate_moon_population(planets, config, constants, result,
                                       error),
              "skip-fixture run must succeed: " + error);
    CHECK_MSG(result.outcomes.size() == planets.size(),
              "every planet must produce exactly one outcome");

    CHECK_MSG(reason_of(result, "deferred") == "parent_not_activated",
              "deferred/unbound planet must skip parent_not_activated");
    CHECK_MSG(reason_of(result, "nomass") == "parent_mass_unavailable",
              "zero planet mass must skip parent_mass_unavailable");
    CHECK_MSG(reason_of(result, "nohost") == "host_mass_unavailable",
              "missing host mass must skip host_mass_unavailable");
    CHECK_MSG(reason_of(result, "binary") == "host_hierarchy_ambiguous",
              "barycenter parent must skip host_hierarchy_ambiguous");
    CHECK_MSG(reason_of(result, "badecc") == "parent_orbit_invalid",
              "eccentricity >= 1 must skip parent_orbit_invalid");
    CHECK_MSG(reason_of(result, "badmu") == "parent_orbit_invalid",
              "NaN mu must skip parent_orbit_invalid");
    CHECK_MSG(reason_of(result, "badepoch") == "parent_orbit_invalid",
              "negative epoch must skip parent_orbit_invalid");
    CHECK_MSG(reason_of(result, "nanmass") == "parent_mass_unavailable",
              "NaN planet mass must skip parent_mass_unavailable");
    CHECK_MSG(reason_of(result, "nanhost") == "host_mass_unavailable",
              "NaN host mass must skip host_mass_unavailable");
    CHECK_MSG(reason_of(result, "closein") == "no_stable_slot",
              "close-in planet must skip no_stable_slot");

    // tinyplanet: R=1e5 m, mass 1e20 kg => density ~2.39e4 kg/m^3; at
    // 0.02 AU the Hill radius is ~7.6e5 m, so r_out = 0.35 r_H ~ 2.7e5 m
    // while a_min_periapsis = 1.25 * 2.456 * R * (rho_p/rho_m)^(1/3)
    // ~ 6.1e5 m: the outer limit cannot clear the Roche limit =>
    // deterministic structural skip no_stable_slot.
    CHECK_MSG(reason_of(result, "tinyplanet") == "no_stable_slot",
              "tiny close-in planet must skip no_stable_slot");

    // All skips carry decision Skipped, zero moons, and non-empty moons
    // vector empty.
    for (const PlanetMoonOutcome& o : result.outcomes) {
        CHECK_MSG(o.decision == MoonOutcomeDecision::Skipped,
                  "skip fixture: all decisions must be Skipped");
        CHECK_MSG(!o.reason_code.empty(),
                  "every skip must carry a reason code");
        CHECK_MSG(o.moons.empty(), "skipped planets must have no moons");
        CHECK_MSG(!o.inputs_hash.empty() && o.inputs_hash.size() == 64,
                  "every outcome must carry a 64-hex inputs hash");
    }

    // no_population_band: a custom band window that excludes the mass.
    MoonConfig banded;
    banded.bands = {PopulationBand{"rocky", 0.0, 2.0, 2, {1.0}}};
    const std::vector<MoonPlanetInput> heavy = {
        make_planet("TESTSYS", "outside", 1.0 * kAU, 0.01, 5.0 * kEarthMass,
                    true, 2.0e7, true, kSolarMass)};
    CHECK(generate_moon_population(heavy, banded, constants, result, error));
    CHECK_MSG(reason_of(result, "outside") == "no_population_band",
              "mass outside every band must skip no_population_band");
}

// ═══════════════════════════════════════════════════════════════════════
// Forced drop path (deterministic geometry trap) + trim path
// ═══════════════════════════════════════════════════════════════════════
// Geometry: Earth-mass planet with known radius, solar-mass host, orbit
// chosen so the outer Hill limit clears the Roche limit (structural gate
// passes) but the anchor draw sits exactly at r_out when the margin band
// collapses to [1,1]. Then apoapsis a(1+e) > r_out for every e > 0 draw
// (u = (x>>11)*2^-53 == 0 has probability 2^-53 and a pinned seed cannot
// hit it), so EVERY candidate fails the bounded budget => deterministic
// drop. The positive control relaxes the margins and caps e at 0.04 so
// apoapsis always clears.
MoonPlanetInput drop_trap_planet() {
    // r_out = 1.5 * a_min_periapsis (comfortable structural margin).
    // a_min_periapsis = 1.25 * 2.456 * R * (rho_p/rho_m)^(1/3)
    const double r_eff = kEarthRadius;
    const double rho_p = kEarthMass / (kFourThirdsPi * r_eff * r_eff *
                                       r_eff);
    const double a_min = 1.25 * 2.456 * r_eff * std::cbrt(rho_p / 3000.0);
    const double r_out = 1.5 * a_min;
    const double r_hill = r_out / 0.35;
    const double a_p = r_hill / std::cbrt(kEarthMass / (3.0 * kSolarMass));
    return make_planet("TRAP", "trapb", a_p, 0.0, kEarthMass, true,
                       kEarthRadius, true, kSolarMass);
}

MoonConfig forced_count_config(double margin_min, double margin_max,
                               double max_ecc) {
    MoonConfig c;
    c.bands = {PopulationBand{"rocky", 0.0, 2.0, 2, {0.0, 1.0}}};
    c.outer_anchor_margin_min = margin_min;
    c.outer_anchor_margin_max = margin_max;
    c.max_eccentricity = max_ecc;
    return c;
}

void test_drop_and_trim() {
    MoonConstants constants = test_constants();
    MoonPopulationResult result;
    std::string error;
    const std::vector<MoonPlanetInput> planets = {drop_trap_planet()};

    // Drop config: margins [1,1], default e cap 0.06, retries 3.
    MoonConfig drop_config =
        forced_count_config(1.0, 1.0, 0.06);
    CHECK_MSG(generate_moon_population(planets, drop_config, constants,
                                       result, error),
              "drop-config run must succeed: " + error);
    CHECK_MSG(result.outcomes.size() == 1, "drop fixture: one outcome");
    const PlanetMoonOutcome& dropped = result.outcomes[0];
    CHECK_MSG(dropped.decision == MoonOutcomeDecision::ZeroMoons,
              "every candidate failing the retry budget must yield "
              "zero_moons");
    CHECK_MSG(dropped.moons.empty(), "dropped planet must have no moons");
    CHECK_MSG(dropped.reason_code.empty(),
              "zero_moons outcomes carry no reason code");
    CHECK_MSG(dropped.notes == "dropped_after_retry_budget:count=1",
              "drop note must be exact, got: '" + dropped.notes + "'");

    // Determinism of the drop path.
    MoonPopulationResult again;
    CHECK(generate_moon_population(planets, drop_config, constants, again,
                                   error));
    CHECK_MSG(again.batch_hash == result.batch_hash &&
                  again.outcomes[0].notes == result.outcomes[0].notes,
              "drop path must be deterministic");

    // Positive control: relaxed margins + e cap 0.04 => one moon.
    MoonConfig control = forced_count_config(1.05, 1.25, 0.04);
    CHECK_MSG(generate_moon_population(planets, control, constants, result,
                                       error),
              "control run must succeed: " + error);
    const PlanetMoonOutcome& ok = result.outcomes[0];
    CHECK_MSG(ok.decision == MoonOutcomeDecision::MoonsGenerated,
              "positive control must generate a moon");
    CHECK_MSG(ok.moons.size() == 1, "positive control: exactly one moon");
    CHECK_MSG(ok.notes.empty(), "positive control must have no notes");
    if (!ok.moons.empty()) {
        const GeneratedMoon& moon = ok.moons[0];
        CHECK_MSG(moon.ladder_index == 0, "single moon is index 0");
        CHECK_MSG(moon.designation_number == 1, "designation number 1");
        CHECK_MSG(moon.mass_kg > 0.0 && moon.mass_kg < kEarthMass,
                  "moon mass must be positive and below the planet's");
        CHECK_MSG(moon.eccentricity >= 0.0 &&
                      moon.eccentricity <= 0.04 + 1.0e-15,
                  "moon eccentricity must respect the capped draw");
    }

    // Trim path (deterministic): a custom band forces drawn_count = 3 on
    // EVERY draw (probabilities {0,0,0,1}); the planet geometry is
    // engineered so that exactly two ladder slots clear the Roche limit
    // for EVERY anchor draw (r_out = 1.8 * a_min_periapsis):
    //   slot k=0: a_outermost in [1.440, 1.714] a_min       (always fits)
    //   slot k=1: a_outermost/1.35 in [1.067, 1.270] a_min  (always fits)
    //   slot k=2: a_outermost/1.35^2 in [0.790, 0.941] a_min (never fits)
    // With the e cap at 0.04 both surviving slots also pass candidate
    // validation for every draw (periapsis >= 1.067*0.96 = 1.024 a_min;
    // apoapsis <= 1.714*1.04 = 1.783 a_min <= r_out = 1.8 a_min), so the
    // outcome is exactly two moons with the exact trim note. Every
    // inequality carries >= 2% margin, far beyond floating-point rounding.
    MoonConfig trim_config;
    trim_config.bands = {
        PopulationBand{"rocky", 0.0, 2.0, 3, {0.0, 0.0, 0.0, 1.0}}};
    trim_config.max_eccentricity = 0.04;
    // Earth-like with known radius; semimajor axis engineered via
    // r_H = (1.8 * a_min_periapsis) / 0.35.
    const double rho_earth =
        kEarthMass / (kFourThirdsPi * kEarthRadius * kEarthRadius *
                      kEarthRadius);
    const double a_min_trim =
        1.25 * 2.456 * kEarthRadius * std::cbrt(rho_earth / 3000.0);
    const double a_p_trim = (1.8 * a_min_trim / 0.35) /
                            (0.99 * std::cbrt(kEarthMass /
                                              (3.0 * kSolarMass)));
    const std::vector<MoonPlanetInput> trim_planets = {
        make_planet("TRIM", "trimb", a_p_trim, 0.01, kEarthMass, true,
                    kEarthRadius, true, kSolarMass)};
    CHECK_MSG(generate_moon_population(trim_planets, trim_config, constants,
                                       result, error),
              "trim fixture run must succeed: " + error);
    CHECK_MSG(result.outcomes.size() == 1, "trim fixture: one outcome");
    const PlanetMoonOutcome& trimmed = result.outcomes[0];
    CHECK_MSG(trimmed.decision == MoonOutcomeDecision::MoonsGenerated,
              "trim fixture must generate the surviving moons");
    CHECK_MSG(trimmed.moons.size() == 2,
              "exactly two of the three drawn slots must survive the "
              "ladder fit");
    CHECK_MSG(trimmed.notes == "trimmed_to_fit_stability:requested=3;kept=2",
              "trim note must be exact, got: '" + trimmed.notes + "'");
    for (std::size_t k = 0; k < trimmed.moons.size(); ++k) {
        CHECK_MSG(trimmed.moons[k].ladder_index == k &&
                      trimmed.moons[k].designation_number == k + 1,
                  "trimmed moons keep ascending ladder indices and "
                  "contiguous designations");
    }
}

// ═══════════════════════════════════════════════════════════════════════
// Representative fixture: physical invariants, naming, warnings, bounds
// ═══════════════════════════════════════════════════════════════════════
const MoonPlanetInput* find_planet(const std::vector<MoonPlanetInput>& planets,
                                   const PlanetMoonOutcome& outcome);

std::vector<MoonPlanetInput> representative_fixture() {
    std::vector<MoonPlanetInput> planets;
    planets.push_back(earth_like("b"));            // rocky, radius known
    planets.push_back(earth_like("c"));
    planets.push_back(jupiter_like("d"));          // giant, radius known
    planets.push_back(jupiter_like("e"));
    // Missing radius => P2 assumed tier.
    MoonPlanetInput no_radius = jupiter_like("f");
    no_radius.has_planet_radius = false;
    no_radius.planet_radius_m = 0.0;
    planets.push_back(no_radius);
    // Close-in giant: few or no moons.
    MoonPlanetInput close_giant = make_planet(
        "TESTSYS", "g", 0.05 * kAU, 0.01, 1.8982e27, true, 6.9911e7, true,
        kSolarMass);
    planets.push_back(close_giant);
    // Super-Earth.
    planets.push_back(make_planet("TESTSYS", "h", 0.3 * kAU, 0.02,
                                  8.0 * kEarthMass, true, 1.8e7, true,
                                  kSolarMass));
    // Neptune-like (icy moon tier boundary at 20 M_E).
    planets.push_back(make_planet("TESTSYS", "i", 0.8 * kAU, 0.01,
                                  25.0 * kEarthMass, true, 2.46e7, true,
                                  kSolarMass));
    return planets;
}

void check_moon_physics(const MoonPlanetInput& in,
                        const GeneratedMoon& moon) {
    const double r_hill = hill_radius_of(in);
    const double r_out = 0.35 * r_hill;
    const double a_min = roche_min_periapsis(in);
    const double r_eff = in.has_planet_radius ? in.planet_radius_m
                                              : assumed_planet_radius(in);
    CHECK_MSG(moon.mass_kg > 0.0 && moon.mass_kg < in.planet_mass_kg,
              "moon mass must satisfy 0 < m < M_planet");
    CHECK_MSG(moon.mass_kg / in.planet_mass_kg < 1.5e-2 + 1.0e-15,
              "mass ratio must respect the large-band ceiling");
    CHECK_MSG(moon.radius_m > 0.0 && moon.radius_m < r_eff,
              "moon radius must be positive and below the parent radius");
    CHECK_MSG(moon.eccentricity >= 0.0 && moon.eccentricity <= 0.06 + 1e-15,
              "eccentricity must be bounded");
    CHECK_MSG(moon.inclination_deg >= 0.0 &&
                  moon.inclination_deg <= 5.0 + 1e-12,
              "inclination must be bounded");
    CHECK_MSG(moon.lon_asc_node_deg >= 0.0 && moon.lon_asc_node_deg < 360.0,
              "node must be in [0, 360)");
    CHECK_MSG(moon.arg_periapsis_deg >= 0.0 &&
                  moon.arg_periapsis_deg < 360.0,
              "arg of periapsis must be in [0, 360)");
    CHECK_MSG(moon.mean_anomaly_at_epoch_deg >= 0.0 &&
                  moon.mean_anomaly_at_epoch_deg < 360.0,
              "mean anomaly must be in [0, 360)");
    CHECK_MSG(moon.epoch_game_us == in.epoch_game_us,
              "moon must inherit the parent epoch");
    CHECK_MSG(moon.semi_major_axis_m * (1.0 - moon.eccentricity) >=
                  a_min * (1.0 - 1.0e-12),
              "moon periapsis must clear the Roche limit");
    CHECK_MSG(moon.semi_major_axis_m * (1.0 + moon.eccentricity) <=
                  r_out * (1.0 + 1.0e-12),
              "moon apoapsis must stay inside the outer Hill limit");
    const double mu_expected = kG * (in.planet_mass_kg + moon.mass_kg);
    CHECK_MSG(near(moon.mu_m3_s2, mu_expected),
              "mu must equal G*(M_planet + M_moon)");
    const double period_expected =
        2.0 * kepler::generation::kPi *
        std::sqrt(moon.semi_major_axis_m * moon.semi_major_axis_m *
                      moon.semi_major_axis_m /
                  moon.mu_m3_s2);
    CHECK_MSG(near(moon.orbital_period_seconds, period_expected, 1.0e-12),
              "period must satisfy Kepler III for the recorded mu");
    // Canonical text contract.
    CHECK_MSG(!moon.canonical_text.empty() &&
                  moon.canonical_text.rfind("moon-canonical-v1\n", 0) == 0,
              "canonical text must start with the version header");
    CHECK_MSG(kepler::catalog::Sha256::hex_of(moon.canonical_text) ==
                  moon.canonical_hash,
              "canonical hash must equal sha256 of the canonical text");
    // Warning order contract.
    std::vector<std::string> expected_warnings;
    if (moon.assumed_parent_radius) {
        expected_warnings.push_back("parent_radius_assumed");
    }
    if (moon.large_satellite_exception) {
        expected_warnings.push_back("large_satellite_exception");
    }
    expected_warnings.push_back("density_assumed");
    expected_warnings.push_back("inclination_plane_assumed");
    expected_warnings.push_back("synthetic_phase");
    CHECK_MSG(moon.warnings == expected_warnings,
              "warning codes must follow the documented fixed order");
    CHECK_MSG(moon.assumed_parent_radius == !in.has_planet_radius,
              "assumed-radius flag must match the input tier");
    // Large-band flag consistency (q >= regular band max 3e-4).
    const double q = moon.mass_kg / in.planet_mass_kg;
    CHECK_MSG(moon.large_satellite_exception == (q >= 3.0e-4),
              "large-satellite flag must match the q band");
}

void test_representative() {
    MoonConfig config;
    MoonConstants constants = test_constants();
    MoonPopulationResult result;
    std::string error;
    const std::vector<MoonPlanetInput> planets = representative_fixture();
    CHECK_MSG(generate_moon_population(planets, config, constants, result,
                                       error),
              "representative run must succeed: " + error);
    CHECK_MSG(result.outcomes.size() == planets.size(),
              "one outcome per planet");

    std::uint64_t total_moons = 0;
    std::vector<std::uint64_t> seen_seeds;
    // Designations are contiguous per SYSTEM (policy §6): a system's second
    // moon-bearing planet continues the numbering across its planets.
    std::map<std::string, std::size_t> system_moon_seen;
    for (const PlanetMoonOutcome& outcome : result.outcomes) {
        // Decision consistency.
        CHECK_MSG(outcome.moons.empty()
                      ? (outcome.decision == MoonOutcomeDecision::ZeroMoons ||
                         (outcome.decision == MoonOutcomeDecision::Skipped &&
                          !outcome.reason_code.empty()))
                      : outcome.decision ==
                            MoonOutcomeDecision::MoonsGenerated,
                  "decision must agree with the moon count");
        CHECK_MSG(outcome.moons.size() <= 20,
                  "hard assignment limit: <= 20 moons per planet");
        // Rocky-class planets (band 0) never exceed their band cap.
        if (outcome.population_band_index == 0) {
            CHECK_MSG(outcome.moons.size() <= 2,
                      "rocky planets must respect the cap of 2");
        }
        // Ladder order, contiguity, seed uniqueness.
        std::size_t previous_index = 0;
        for (std::size_t k = 0; k < outcome.moons.size(); ++k) {
            const GeneratedMoon& moon = outcome.moons[k];
            CHECK_MSG(moon.ladder_index > previous_index ||
                          (k == 0 && moon.ladder_index == 0),
                      "ladder indices must ascend");
            previous_index = moon.ladder_index;
            CHECK_MSG(moon.designation_number ==
                          ++system_moon_seen[outcome.system_designation],
                      "designation numbers must be contiguous per system");
            seen_seeds.push_back(moon.moon_seed);
            check_moon_physics(*find_planet(planets, outcome), moon);
            total_moons += 1;
        }
        // Sibling non-crossing: outer periapsis above inner apoapsis.
        for (std::size_t k = 1; k < outcome.moons.size(); ++k) {
            const GeneratedMoon& inner = outcome.moons[k - 1];
            const GeneratedMoon& outer = outcome.moons[k];
            CHECK_MSG(outer.semi_major_axis_m *
                          (1.0 - outer.eccentricity) >
                          inner.semi_major_axis_m *
                              (1.0 + inner.eccentricity),
                      "sibling moon orbits must not cross");
        }
    }
    CHECK_MSG(total_moons > 0,
              "representative fixture must generate some moons");
    {
        std::vector<std::uint64_t> sorted_seeds = seen_seeds;
        std::sort(sorted_seeds.begin(), sorted_seeds.end());
        const bool unique = std::unique(sorted_seeds.begin(),
                                        sorted_seeds.end()) ==
                            sorted_seeds.end();
        CHECK_MSG(unique,
                  "moon_seed must be unique within a run (body_provenance "
                  "UNIQUE(run, seed) contract)");
    }
}

const MoonPlanetInput* find_planet(const std::vector<MoonPlanetInput>& planets,
                                   const PlanetMoonOutcome& outcome) {
    for (const MoonPlanetInput& in : planets) {
        if (in.system_designation == outcome.system_designation &&
            in.planet_designation == outcome.planet_designation) {
            return &in;
        }
    }
    return nullptr;
}

// ═══════════════════════════════════════════════════════════════════════
// Rocky-vs-giant scaling and count bounds over a large pinned fixture
// ═══════════════════════════════════════════════════════════════════════
void test_scaling() {
    MoonConfig config;
    MoonConstants constants = test_constants();
    MoonPopulationResult result;
    std::string error;

    std::vector<MoonPlanetInput> planets;
    for (int k = 0; k < 120; ++k) {
        const std::string name = std::format("R{:03d}", k);
        planets.push_back(make_planet("SCALING", name, 1.0 * kAU, 0.0167,
                                      kEarthMass, true, kEarthRadius, true,
                                      kSolarMass));
    }
    for (int k = 0; k < 120; ++k) {
        const std::string name = std::format("G{:03d}", k);
        // Giants: no NASA radius (assumed tier exercises P2 at scale).
        planets.push_back(make_planet("SCALING", name, 1.0 * kAU, 0.0167,
                                      150.0 * kEarthMass, false, 0.0, true,
                                      kSolarMass));
    }
    CHECK_MSG(generate_moon_population(planets, config, constants, result,
                                       error),
              "scaling run must succeed: " + error);

    double rocky_total = 0.0;
    double giant_total = 0.0;
    std::size_t rocky_max = 0;
    std::size_t giant_max = 0;
    std::size_t giant_with_moons = 0;
    for (const PlanetMoonOutcome& outcome : result.outcomes) {
        CHECK_MSG(outcome.moons.size() <= 20, "hard cap must hold");
        if (outcome.population_band_index == 0) {
            rocky_total += static_cast<double>(outcome.moons.size());
            rocky_max = std::max(rocky_max, outcome.moons.size());
            CHECK_MSG(outcome.moons.size() <= 2,
                      "rocky planets must never exceed 2 moons");
        } else {
            giant_total += static_cast<double>(outcome.moons.size());
            giant_max = std::max(giant_max, outcome.moons.size());
            if (!outcome.moons.empty()) {
                ++giant_with_moons;
            }
        }
    }
    const double rocky_mean = rocky_total / 120.0;
    const double giant_mean = giant_total / 120.0;
    CHECK_MSG(giant_mean > rocky_mean,
              "giants must average more moons than rocky planets");
    CHECK_MSG(giant_max >= 3,
              "some giants must carry more than the rocky cap");
    CHECK_MSG(giant_with_moons >= 90,
              "the giant distribution must populate most giants");
    CHECK_MSG(rocky_mean < 1.0,
              "rocky planets must stay mostly moon-less or single-moon");
}

// ═══════════════════════════════════════════════════════════════════════
// Determinism: double run, shuffled inputs, changed config/seed/inputs
// ═══════════════════════════════════════════════════════════════════════
void test_determinism() {
    MoonConfig config;
    MoonConstants constants = test_constants();
    const std::vector<MoonPlanetInput> planets = representative_fixture();

    MoonPopulationResult first;
    MoonPopulationResult second;
    std::string error;
    CHECK(generate_moon_population(planets, config, constants, first,
                                   error));
    CHECK(generate_moon_population(planets, config, constants, second,
                                   error));
    CHECK_MSG(first.batch_hash == second.batch_hash,
              "double run must produce the same batch hash");
    CHECK_MSG(first.outcomes.size() == second.outcomes.size(),
              "double run must produce the same outcome count");
    bool identical = first.outcomes.size() == second.outcomes.size();
    for (std::size_t k = 0;
         identical && k < first.outcomes.size(); ++k) {
        const PlanetMoonOutcome& a = first.outcomes[k];
        const PlanetMoonOutcome& b = second.outcomes[k];
        identical = a.system_designation == b.system_designation &&
                    a.planet_designation == b.planet_designation &&
                    a.decision == b.decision && a.reason_code ==
                                                     b.reason_code &&
                    a.notes == b.notes && a.inputs_hash == b.inputs_hash &&
                    a.planet_subseed == b.planet_subseed &&
                    a.moons.size() == b.moons.size();
        for (std::size_t m = 0;
             identical && m < a.moons.size(); ++m) {
            identical = a.moons[m].canonical_text == b.moons[m].canonical_text &&
                        a.moons[m].canonical_hash == b.moons[m].canonical_hash &&
                        a.moons[m].moon_seed == b.moons[m].moon_seed &&
                        a.moons[m].mass_kg == b.moons[m].mass_kg &&
                        a.moons[m].semi_major_axis_m ==
                            b.moons[m].semi_major_axis_m &&
                        a.moons[m].warnings == b.moons[m].warnings;
        }
    }
    CHECK_MSG(identical,
              "double run must be byte-equivalent (REQ-013-003)");

    // Shuffled (reversed + rotated) input order must not matter.
    std::vector<MoonPlanetInput> shuffled = planets;
    std::reverse(shuffled.begin(), shuffled.end());
    std::rotate(shuffled.begin(), shuffled.begin() + 3, shuffled.end());
    MoonPopulationResult shuffled_result;
    CHECK(generate_moon_population(shuffled, config, constants,
                                   shuffled_result, error));
    CHECK_MSG(shuffled_result.batch_hash == first.batch_hash,
              "input order must not affect the result");
    CHECK_MSG(shuffled_result.outcomes.size() == first.outcomes.size(),
              "input order must not affect outcome count");

    // Changed seed => different population (new run identity by
    // construction).
    MoonConfig other_seed = config;
    other_seed.seed += 0x9E3779B97F4A7C15ULL;
    MoonPopulationResult seed_result;
    CHECK(generate_moon_population(planets, other_seed, constants,
                                   seed_result, error));
    CHECK_MSG(seed_result.batch_hash != first.batch_hash,
              "a changed seed must produce a different batch hash");

    // Changed spacing => different geometry.
    MoonConfig other_spacing = config;
    other_spacing.sibling_spacing_factor = 1.6;
    MoonPopulationResult spacing_result;
    CHECK(generate_moon_population(planets, other_spacing, constants,
                                   spacing_result, error));
    CHECK_MSG(spacing_result.batch_hash != first.batch_hash,
              "a changed spacing factor must change the population");

    // Changed planet mass => different inputs hash and population. The
    // batch hash covers only canonical moon texts, so the check targets a
    // planet that actually generated moons in the baseline run (deterministic
    // under the fixed seed); a rocky planet could legitimately draw 0 moons,
    // in which case a mass change alone cannot alter the batch hash.
    std::size_t target_outcome = first.outcomes.size();
    for (std::size_t k = 0; k < first.outcomes.size(); ++k) {
        if (!first.outcomes[k].moons.empty()) {
            target_outcome = k;
            break;
        }
    }
    CHECK_MSG(target_outcome < first.outcomes.size(),
              "fixture must generate at least one moon for the "
              "input-sensitivity check");
    const std::string target_system = first.outcomes[target_outcome]
                                          .system_designation;
    const std::string target_planet =
        first.outcomes[target_outcome].planet_designation;
    std::vector<MoonPlanetInput> heavier = planets;
    bool target_found = false;
    for (MoonPlanetInput& in : heavier) {
        if (in.system_designation == target_system &&
            in.planet_designation == target_planet) {
            in.planet_mass_kg *= 1.5;
            in.mu_m3_s2 = kG * (kSolarMass + in.planet_mass_kg);
            target_found = true;
            break;
        }
    }
    CHECK_MSG(target_found, "target planet must exist in the input list");
    MoonPopulationResult heavier_result;
    CHECK(generate_moon_population(heavier, config, constants,
                                   heavier_result, error));
    bool heavier_target_seen = false;
    for (const PlanetMoonOutcome& outcome : heavier_result.outcomes) {
        if (outcome.system_designation == target_system &&
            outcome.planet_designation == target_planet) {
            heavier_target_seen = true;
            CHECK_MSG(outcome.inputs_hash !=
                          first.outcomes[target_outcome].inputs_hash,
                      "changed planet inputs must change the inputs hash");
        }
    }
    CHECK_MSG(heavier_target_seen, "target outcome must survive the rerun");
    CHECK_MSG(heavier_result.batch_hash != first.batch_hash,
              "changed planet inputs must change the population");

    // inputs_hash determinism: same inputs, two runs.
    MoonPopulationResult again;
    CHECK(generate_moon_population(planets, config, constants, again,
                                   error));
    bool hashes_match = again.outcomes.size() == first.outcomes.size();
    for (std::size_t k = 0;
         hashes_match && k < again.outcomes.size(); ++k) {
        hashes_match = again.outcomes[k].inputs_hash ==
                       first.outcomes[k].inputs_hash;
    }
    CHECK_MSG(hashes_match, "inputs hashes must be deterministic");
}

// ═══════════════════════════════════════════════════════════════════════
// Naming contract
// ═══════════════════════════════════════════════════════════════════════
void test_naming() {
    CHECK_MSG(moon_local_designation("11 Com", 1) == "11 Com-M01",
              "designation must be <system>-M<k> zero-padded");
    CHECK_MSG(moon_local_designation("TESTSYS", 20) == "TESTSYS-M20",
              "designation 20 must fit two digits");
    CHECK_MSG(moon_display_name("KOINTREAU-4", 3) == "KOINTREAU-4 moon 3",
              "display name must be '<system> moon <k>'");
    // VARCHAR(64) headroom: systems.internal_designation is VARCHAR(32).
    CHECK_MSG(moon_local_designation(std::string(32, 'S'), 20).size() <= 64,
              "designation must fit celestial_bodies.local_designation");
}

} // namespace

int main() {
    test_config();
    test_constants_and_shapes();
    test_skip_reasons();
    test_drop_and_trim();
    test_representative();
    test_scaling();
    test_determinism();
    test_naming();

    if (g_failures > 0) {
        std::cerr << "kepler_validation_moons: FAIL (" << g_failures <<
            " of " << g_checks << " checks failed)\n";
        return EXIT_FAILURE;
    }
    std::cout << "kepler_validation_moons: PASS (" << g_checks <<
        " checks)\n";
    return EXIT_SUCCESS;
}