// Kepler-1007 deterministic generation validation test (K1007-007 Phase 2).
//
// CTest name: kepler_validation_generation. ALWAYS registered. Covers the
// assignment requirement register R001–R022 (assignments/K1007-007/
// assignment-progress.md) against the pure src/generation/ core:
//
//   - RNG/math golden vectors (FNV-1a published vectors, splitmix64 pinned
//     vectors, Kepler III round-trips, Earth–Sun mu, BJD<->epoch, M0);
//   - config validation + config identity;
//   - eligibility rules R-ELIG-01…04: every stable reason code, duplicate/
//     missing identities, plausibility window, no 1 M_sun placeholder,
//     records never deleted, order-independent determinism;
//   - the offline input adapter over a synthetic snapshot (missing vs
//     malformed vs observed states, unit literals, D-ERRSIGN uncertainty,
//     source observation keys, canonical host ordering);
//   - completion: the Kepler-1007-b reference case (observed e=0 vs the
//     generated e=0 assumption, 89.94 deg sky frame, unknown Omega, period
//     without phase anchor), gap paths (R-CMP-A2/P1/E1/I1/OM1/W1/M0-1/
//     M0-2/MU1/MU2/EP1), fail-closed paths (no scale element, missing host
//     mass, unexpected unit), mu cross-check flag-not-modify, low-quality
//     Tperi flag, R6 re-validation, provenance shape invariants;
//   - determinism: double-run and shuffled-input byte-identical canonical
//     text, seed sensitivity;
//   - canonical text contract (escaping, fixed field order, double
//     round-trip).
//
// No database, no network, no environment dependency, no assert (all
// checks remain active in Release).

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/normalize.hpp"
#include "catalog/selection.hpp"
#include "catalog/tap_query.hpp"
#include "db/orbit_rules.hpp"
#include "generation/canonical.hpp"
#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"
#include "generation/orbital_math.hpp"
#include "generation/rng.hpp"

using namespace kepler;

// ── Check harness (same pattern as the other validation tests) ───────────

int g_checks = 0;
int g_failures = 0;

void record_check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAILED: " << what << '\n';
    }
}

#define CHECK(cond) record_check(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) record_check(static_cast<bool>(cond), msg)

// ── Seeded constants (offline copies of migrations/V001__foundation.sql
// seed values — the pure core injects them; tests never read the DB) ──────

catalog::UnitConstants seeded_unit_constants() {
    catalog::UnitConstants constants;
    constants.solar_mass_kg = 1.98847e30;
    constants.earth_mass_kg = 5.9722e24;
    constants.earth_radius_m = 6.371e6;
    constants.solar_radius_m = 6.957e8;
    constants.solar_luminosity_w = 3.828e26;
    return constants;
}

generation::GenerationConstants seeded_constants() {
    generation::GenerationConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = 6.67430e-11;
    constants.astronomical_unit_m = 1.495978707e11;
    constants.units = seeded_unit_constants();
    return constants;
}

generation::GenerationConfig default_config() {
    generation::GenerationConfig config;
    std::string error;
    if (!config.validate(error)) {
        std::cerr << "FAILED: default config invalid: " << error << '\n';
        ++g_failures;
    }
    return config;
}

// ── DTO builders for the pure unit cases ──────────────────────────────────

generation::ObservedValue observed(double value, std::optional<std::string> unit,
                                   std::string key,
                                   std::optional<double> uncertainty =
                                       std::nullopt) {
    generation::ObservedValue result;
    result.state = generation::ValueState::Observed;
    result.value = value;
    result.unit = std::move(unit);
    result.uncertainty = uncertainty;
    result.source_observation_key = std::move(key);
    return result;
}

generation::ObservedValue missing() {
    generation::ObservedValue result;
    result.state = generation::ValueState::Missing;
    return result;
}

generation::ObservedValue malformed(std::string note) {
    generation::ObservedValue result;
    result.state = generation::ValueState::Malformed;
    result.note = std::move(note);
    return result;
}

std::optional<std::string> unit(std::string_view text) {
    return std::optional<std::string>{std::string(text)};
}

generation::HostInputs make_host(std::string hostname,
                                 generation::ObservedValue mass) {
    generation::HostInputs host;
    host.hostname = std::move(hostname);
    host.st_mass = std::move(mass);
    return host;
}

// A planet with selectively observed fields (nullopt => Missing). Used by
// the completion fixtures; the adapter test exercises the real mapping.
generation::PlanetInputs make_planet(
    std::string pl_name,
    std::optional<double> a_au = 1.0,
    std::optional<double> period_days = 100.0,
    std::optional<double> eccentricity = 0.1,
    std::optional<double> inclination = 2.0,
    std::optional<double> tperi = std::nullopt,
    std::optional<double> bmasse = 1.0) {
    generation::PlanetInputs planet;
    planet.pl_name = std::move(pl_name);
    if (a_au) {
        planet.pl_orbsmax = observed(
            *a_au, unit("AU"), "planet:" + planet.pl_name + ":pl_orbsmax");
    }
    if (period_days) {
        planet.pl_orbper = observed(*period_days, unit("day"),
                                    "planet:" + planet.pl_name + ":pl_orbper");
    }
    if (eccentricity) {
        planet.pl_orbeccen = observed(*eccentricity, std::nullopt,
                                      "planet:" + planet.pl_name + ":pl_orbeccen");
    }
    if (inclination) {
        planet.pl_orbincl = observed(
            *inclination, unit("deg"), "planet:" + planet.pl_name + ":pl_orbincl");
    }
    if (tperi) {
        planet.pl_orbtper = observed(
            *tperi, unit("BJD"), "planet:" + planet.pl_name + ":pl_orbtper");
    }
    if (bmasse) {
        planet.pl_bmasse = observed(
            *bmasse, unit("earth_mass"), "planet:" + planet.pl_name + ":pl_bmasse");
    }
    return planet;
}

const generation::ElementProvenance& element(const generation::OrbitDraft& draft,
                                             std::size_t index) {
    return draft.elements.at(index);
}

bool contains(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

std::string hex64(std::uint64_t value) {
    std::ostringstream out;
    out << "0x" << std::hex << std::setfill('0') << std::setw(16) << value;
    return out.str();
}

// ── R018 support: RNG + orbital math golden vectors ───────────────────────

void test_rng_golden_vectors() {
    // FNV-1a 64 published test vectors.
    CHECK_MSG(generation::fnv1a_64("") == 0xcbf29ce484222325ULL,
              "FNV-1a offset basis: " + hex64(generation::fnv1a_64("")));
    CHECK_MSG(generation::fnv1a_64("a") == 0xaf63dc4c8601ec8cULL,
              "FNV-1a(\"a\"): " + hex64(generation::fnv1a_64("a")));
    CHECK_MSG(generation::fnv1a_64("foobar") == 0x85944171f73967e8ULL,
              "FNV-1a(\"foobar\"): " + hex64(generation::fnv1a_64("foobar")));

    // splitmix64 pinned vectors (same published algorithm; golden values
    // recorded in K1007-007 evidence/verification.md).
    CHECK_MSG(generation::splitmix64(0ULL) == 0xE220A8397B1DCDAFULL,
              "splitmix64(0): " + hex64(generation::splitmix64(0ULL)));
    CHECK_MSG(generation::splitmix64(1ULL) == 0x910A2DEC89025CC1ULL,
              "splitmix64(1): " + hex64(generation::splitmix64(1ULL)));
    CHECK_MSG(generation::splitmix64(2ULL) == 0x975835DE1C9756CEULL,
              "splitmix64(2): " + hex64(generation::splitmix64(2ULL)));
    CHECK_MSG(generation::splitmix64(0xFFFFFFFFFFFFFFFFULL) ==
                  0xE4D971771B652C20ULL,
              "splitmix64(max): " +
                  hex64(generation::splitmix64(0xFFFFFFFFFFFFFFFFULL)));

    // Subseed derivation (architecture-proposal §3.2): deterministic, and
    // separated by every identity component.
    const std::uint64_t base = generation::derive_system_subseed(
        42, "k1007-gen-v1", "universe-populate", "0.1.0", "Kepler-1007");
    CHECK(base == generation::derive_system_subseed(
                      42, "k1007-gen-v1", "universe-populate", "0.1.0",
                      "Kepler-1007"));
    CHECK(base != generation::derive_system_subseed(
                      43, "k1007-gen-v1", "universe-populate", "0.1.0",
                      "Kepler-1007"));
    CHECK(base != generation::derive_system_subseed(
                      42, "k1007-gen-v1", "other-key", "0.1.0", "Kepler-1007"));
    CHECK(base != generation::derive_system_subseed(
                      42, "k1007-gen-v1", "universe-populate", "0.2.0",
                      "Kepler-1007"));
    CHECK(base != generation::derive_system_subseed(
                      42, "k1007-gen-v1", "universe-populate", "0.1.0",
                      "Kepler-1008"));
    const std::uint64_t body0 = generation::derive_body_subseed(base, 0);
    const std::uint64_t body1 = generation::derive_body_subseed(base, 1);
    CHECK(body0 != body1);
    CHECK(body0 == generation::derive_body_subseed(base, 0));

    // Stream determinism + fully specified uniform conversion.
    generation::SeededStream stream_a(body0);
    generation::SeededStream stream_b(body0);
    bool uniform_in_range = true;
    bool sequences_equal = true;
    for (int i = 0; i < 1000; ++i) {
        const double u = stream_a.uniform_unit();
        const double v = stream_b.uniform_unit();
        uniform_in_range = uniform_in_range && u >= 0.0 && u < 1.0;
        sequences_equal = sequences_equal && u == v;
    }
    CHECK_MSG(uniform_in_range, "uniform_unit is always in [0, 1)");
    CHECK_MSG(sequences_equal, "same subseed => identical draw sequence");
    generation::SeededStream stream_c(body1);
    CHECK_MSG(stream_c.draw_u64() != body0,
              "distinct subseeds diverge (sanity)");
    // Angle/range conversions are exact linear maps of the unit draw.
    generation::SeededStream angle_stream(7);
    generation::SeededStream unit_stream(7);
    const double u = unit_stream.uniform_unit();
    CHECK_MSG(angle_stream.uniform_angle_deg() == u * 360.0,
              "uniform_angle_deg = u * 360 exactly");
    // uniform_range consumes the NEXT draw: pin it against a reference
    // stream and check the exact linear map.
    generation::SeededStream ref_stream(7);
    ref_stream.uniform_unit();
    const double v = ref_stream.uniform_unit();
    generation::SeededStream range_stream(7);
    range_stream.uniform_unit(); // first draw (matches u)
    CHECK_MSG(range_stream.uniform_range(5.0, 40.0) == 5.0 + 35.0 * v,
              "uniform_range = lo + (hi-lo)*u exactly");
}

void test_orbital_math_golden_vectors() {
    using namespace generation;

    // frac + angle normalization (R-STB-04).
    CHECK(frac(2.25) == 0.25);
    CHECK(frac(-0.25) == 0.75);
    CHECK(normalize_angle_deg(-90.0) == 270.0);
    CHECK(normalize_angle_deg(360.0) == 0.0);
    CHECK(normalize_angle_deg(-360.0) == 0.0);
    CHECK(normalize_angle_deg(720.5) == 0.5);

    const double G = 6.67430e-11;
    const double M_sun = 1.98847e30;
    const double M_earth = 5.9722e24;
    const double AU = 1.495978707e11;

    // Earth–Sun mu (G*(M_sun + M_earth)) within 1e-4 of the published
    // heliocentric GM.
    const double mu_sun = mu_from_parent_mass(G, M_sun, M_earth);
    CHECK(std::abs(mu_sun - 1.3271244e20) / 1.3271244e20 < 1e-4);

    // Kepler III round-trip both directions (exact within FP rounding).
    const double a = 1.5e11;
    const double P = period_seconds_from_semi_major_axis(mu_sun, a);
    const double a2 = semi_major_axis_from_period(mu_sun, P);
    CHECK(std::abs(a2 - a) / a < 1e-12);
    // 1 AU around the Sun+Earth mass: the sidereal year within 1e-3.
    const double P_year = period_seconds_from_semi_major_axis(mu_sun, AU);
    CHECK(std::abs(P_year - 3.15581e7) / 3.15581e7 < 1e-3);
    // MU1 relative-orbit inversion of (1 AU, 365.25 d) matches the
    // mass-based mu within 1e-3 (tropical vs sidereal year convention).
    const double mu_relative = mu_from_relative_orbit(AU, 365.25 * 86400.0);
    CHECK(std::abs(mu_relative - mu_sun) / mu_sun < 1e-3);

    // BJD <-> epoch_game_us (R-CMP-EP1 convention, E0 = 2450000.0).
    const double E0 = 2450000.0;
    CHECK(bjd_to_epoch_game_us(E0, E0) == 0);
    CHECK(bjd_to_epoch_game_us(2450000.5, E0) == 43200000000LL);
    CHECK(bjd_to_epoch_game_us(2450010.25, E0) == 885600000000LL);
    CHECK(epoch_game_us_to_bjd(43200000000LL, E0) == 2450000.5);
    CHECK(epoch_game_us_to_bjd(0, E0) == E0);
    // Round-trip exact for quarter-day offsets.
    for (double offset : {0.0, 0.25, 0.5, 1.25, -3.75}) {
        const std::int64_t us = bjd_to_epoch_game_us(E0 + offset, E0);
        CHECK_MSG(epoch_game_us_to_bjd(us, E0) == E0 + offset,
                  "BJD <-> epoch_game_us round-trip exact");
    }

    // M0 from a Tperi anchor (R-CMP-M0-1): M0 = 360*frac((E0-Tperi)/P).
    CHECK(mean_anomaly_deg_from_tperi(E0, E0, 1.0) == 0.0);
    CHECK(std::abs(mean_anomaly_deg_from_tperi(E0, E0 - 0.25, 1.0) - 90.0) <
          1e-12);
    CHECK(std::abs(mean_anomaly_deg_from_tperi(E0, E0 + 0.5, 1.0) - 180.0) <
          1e-12);
}

// ── Config validation + identity (R014) ───────────────────────────────────

void test_config() {
    generation::GenerationConfig config = default_config();
    std::string error;

    CHECK_MSG(config.config_identity() == config.config_identity(),
              "config identity is stable across calls");
    const std::string base_identity = config.config_identity();

    // Every validation knob fails closed with a deterministic reason.
    generation::GenerationConfig bad;
    bad.generator_key = "";
    CHECK_MSG(!bad.validate(error) && !error.empty(),
              "empty generator key rejected");
    bad = default_config();
    bad.epoch_anchor_bjd = std::numeric_limits<double>::quiet_NaN();
    CHECK(!bad.validate(error));
    bad = default_config();
    bad.min_plausible_host_mass_solar = 300.0;
    bad.max_plausible_host_mass_solar = 0.008;
    CHECK_MSG(!bad.validate(error), "inverted mass window rejected");
    bad = default_config();
    bad.mu_crosscheck_relative_tolerance = -0.1;
    CHECK(!bad.validate(error));
    bad = default_config();
    bad.inclination.bands.clear();
    CHECK_MSG(!bad.validate(error), "empty band policy rejected");
    bad = default_config();
    bad.inclination.bands[0].frequency = -0.5;
    CHECK(!bad.validate(error));
    bad = default_config();
    bad.inclination.bands[0].min_deg = 5.0;
    bad.inclination.bands[0].max_deg = 5.0;
    CHECK_MSG(!bad.validate(error), "min >= max band rejected");
    bad = default_config();
    for (generation::InclinationBand& band : bad.inclination.bands) {
        band.frequency = 0.0;
    }
    CHECK_MSG(!bad.validate(error), "zero total band frequency rejected");

    // A single-band policy with frequency 1.0 is valid (zero in other
    // bands is valid; R02/R05).
    generation::GenerationConfig single;
    single.inclination.bands = {
        generation::InclinationBand{"only", 1.0, 0.0, 5.0}};
    CHECK_MSG(single.validate(error), "single-band policy valid");

    // Identity changes with every output-affecting knob.
    config.epoch_anchor_bjd = 2450001.0;
    CHECK_MSG(config.config_identity() != base_identity,
              "epoch anchor change changes config identity");
    config = default_config();
    config.inclination.bands[0].frequency = 0.5;
    config.inclination.bands[1].frequency = 0.5;
    CHECK_MSG(config.config_identity() != base_identity,
              "band change changes config identity");
}

// ── R001–R005, R007: eligibility rules ────────────────────────────────────

void test_eligibility_rules() {
    const generation::GenerationConfig config = default_config();

    auto eligible = [](double mass) {
        return make_host("Host", observed(mass, unit("solar_mass"),
                                          "star:Host:st_mass"));
    };

    // Observed mass inside the plausibility window => eligible.
    {
        const std::vector<generation::HostInputs> hosts = {eligible(1.0)};
        const generation::EligibilityResult result =
            generation::evaluate_eligibility(hosts, config);
        CHECK_MSG(result.decisions.size() == 1, "one record per input host");
        CHECK_MSG(result.decisions[0].decision ==
                      generation::EligibilityDecision::Eligible,
                  "observed in-window mass is eligible");
        CHECK_MSG(result.decisions[0].reason_code ==
                      generation::kReasonHostMassObserved,
                  "reason code host_mass_observed");
        CHECK_MSG(result.eligible_hostnames == std::vector<std::string>{"Host"},
                  "eligible hostname list");
        CHECK_MSG(!result.decisions[0].basis_keys.empty() &&
                      result.decisions[0].basis_keys[0] == "star:Host:st_mass",
                  "basis observation key recorded");
        CHECK_MSG(result.decisions[0].basis_hash.size() == 64,
                  "basis hash is sha256 hex (CHAR(64) shape)");
        CHECK_MSG(result.decisions[0].policy_version ==
                      config.eligibility_policy_version,
                  "policy version recorded");
    }

    // Window boundaries are inclusive; outside is excluded. Decisions are
    // canonicalized hostname-ascending ("Above" < "Below" < "Hi" < "Lo"),
    // so look records up by hostname rather than by position.
    {
        const std::vector<generation::HostInputs> hosts = {
            make_host("Lo", eligible(config.min_plausible_host_mass_solar)
                                 .st_mass),
            make_host("Hi", eligible(config.max_plausible_host_mass_solar)
                                 .st_mass),
            make_host("Below", eligible(0.0079).st_mass),
            make_host("Above", eligible(300.1).st_mass),
        };
        const generation::EligibilityResult result =
            generation::evaluate_eligibility(hosts, config);
        CHECK(result.decisions.size() == 4);
        const auto by_hostname =
            [&result](const std::string& hostname)
                -> const generation::EligibilityRecord* {
            for (const generation::EligibilityRecord& record :
                 result.decisions) {
                if (record.hostname == hostname) {
                    return &record;
                }
            }
            return nullptr;
        };
        const generation::EligibilityRecord* lo = by_hostname("Lo");
        const generation::EligibilityRecord* hi = by_hostname("Hi");
        const generation::EligibilityRecord* below = by_hostname("Below");
        const generation::EligibilityRecord* above = by_hostname("Above");
        CHECK_MSG(lo && hi && below && above, "all four records present");
        if (!lo || !hi || !below || !above) {
            return;
        }
        CHECK_MSG(lo->decision == generation::EligibilityDecision::Eligible,
                  "lower window boundary inclusive");
        CHECK_MSG(hi->decision == generation::EligibilityDecision::Eligible,
                  "upper window boundary inclusive");
        CHECK_MSG(below->reason_code ==
                      generation::kReasonHostMassOutOfRange,
                  "below-window mass excluded: host_mass_out_of_range");
        CHECK_MSG(above->reason_code ==
                      generation::kReasonHostMassOutOfRange,
                  "above-window mass excluded: host_mass_out_of_range");
    }

    // Missing / malformed / invalid / wrong-unit states. Canonical order
    // is byte-ascending (Malformed < Missing < Negative < NoUnit <
    // WrongUnit < Zero); look records up by hostname.
    {
        const std::vector<generation::HostInputs> hosts = {
            make_host("Missing", missing()),
            make_host("Malformed", malformed("malformed_number: st_mass")),
            make_host("Zero", observed(0.0, unit("solar_mass"), "star:Zero:st_mass")),
            make_host("Negative",
                      observed(-2.0, unit("solar_mass"), "star:Negative:st_mass")),
            make_host("WrongUnit",
                      observed(1.0, unit("earth_mass"), "star:WrongUnit:st_mass")),
            make_host("NoUnit", observed(1.0, std::nullopt, "star:NoUnit:st_mass")),
        };
        const generation::EligibilityResult result =
            generation::evaluate_eligibility(hosts, config);
        CHECK(result.decisions.size() == 6);
        const auto by_hostname =
            [&result](const std::string& hostname)
                -> const generation::EligibilityRecord* {
            for (const generation::EligibilityRecord& record :
                 result.decisions) {
                if (record.hostname == hostname) {
                    return &record;
                }
            }
            return nullptr;
        };
        const generation::EligibilityRecord* missing_rec =
            by_hostname("Missing");
        const generation::EligibilityRecord* malformed_rec =
            by_hostname("Malformed");
        const generation::EligibilityRecord* zero_rec = by_hostname("Zero");
        const generation::EligibilityRecord* negative_rec =
            by_hostname("Negative");
        const generation::EligibilityRecord* wrong_unit_rec =
            by_hostname("WrongUnit");
        const generation::EligibilityRecord* no_unit_rec =
            by_hostname("NoUnit");
        CHECK_MSG(missing_rec && malformed_rec && zero_rec && negative_rec &&
                      wrong_unit_rec && no_unit_rec,
                  "all six records present");
        if (!missing_rec || !malformed_rec || !zero_rec || !negative_rec ||
            !wrong_unit_rec || !no_unit_rec) {
            return;
        }
        CHECK_MSG(missing_rec->reason_code ==
                      generation::kReasonHostMassUnavailable,
                  "missing host mass: host_mass_unavailable");
        CHECK_MSG(malformed_rec->reason_code ==
                      generation::kReasonHostMassMalformed &&
                      contains(malformed_rec->reason_detail,
                               "malformed_number"),
                  "malformed host mass: host_mass_malformed with reason");
        CHECK_MSG(zero_rec->reason_code ==
                      generation::kReasonHostMassInvalid &&
                      negative_rec->reason_code ==
                          generation::kReasonHostMassInvalid,
                  "non-positive host mass: host_mass_invalid");
        CHECK_MSG(wrong_unit_rec->reason_code ==
                      generation::kReasonUnexpectedUnit &&
                      no_unit_rec->reason_code ==
                          generation::kReasonUnexpectedUnit,
                  "wrong/absent unit: unexpected_unit (never reinterpreted)");
        CHECK_MSG(result.eligible_hostnames.empty(),
                  "no eligible systems in the failure fixture");
    }

    // No 1 M_sun placeholder: a missing mass is EXCLUDED, never defaulted
    // (R002; the superseded MU3/P2 placeholder is prohibited).
    {
        const std::vector<generation::HostInputs> hosts = {make_host("X", missing())};
        const generation::EligibilityResult result =
            generation::evaluate_eligibility(hosts, config);
        CHECK_MSG(result.decisions[0].decision ==
                      generation::EligibilityDecision::Excluded,
                  "missing mass excluded (no placeholder substitution)");
    }

    // Missing + duplicate identities: explicit records, never deleted (R005).
    {
        const std::vector<generation::HostInputs> hosts = {
            eligible(1.0), // "Host" first occurrence
            make_host("", missing()),
            eligible(0.9), // duplicate of "Host"
        };
        const generation::EligibilityResult result =
            generation::evaluate_eligibility(hosts, config);
        CHECK_MSG(result.decisions.size() == 3,
                  "every input host yields exactly one record (no deletion)");
        // Canonical order: "" < "Host".
        CHECK_MSG(result.decisions[0].hostname == "" &&
                      result.decisions[0].reason_code ==
                          generation::kReasonMissingHostname,
                  "empty hostname: missing_hostname record");
        CHECK_MSG(result.decisions[1].hostname == "Host" &&
                      result.decisions[1].decision ==
                          generation::EligibilityDecision::Eligible,
                  "first occurrence evaluated normally");
        CHECK_MSG(result.decisions[2].hostname == "Host" &&
                      result.decisions[2].reason_code ==
                          generation::kReasonDuplicateHostname &&
                      result.decisions[2].decision ==
                          generation::EligibilityDecision::Excluded,
                  "duplicate hostname: duplicate_hostname record kept");
        CHECK_MSG(result.eligible_hostnames == std::vector<std::string>{"Host"},
                  "duplicate does not create a second eligible entry");
    }

    // Determinism: byte-identical canonical text across double runs and
    // input reorderings (R004, REQ-007-006).
    {
        std::vector<generation::HostInputs> hosts = {
            eligible(1.0),
            make_host("Alpha", eligible(0.8).st_mass),
            make_host("Beta", missing()),
            make_host("Gamma", eligible(2.5).st_mass),
            make_host("Delta", malformed("out_of_bounds: st_mass")),
        };
        const generation::EligibilityResult first =
            generation::evaluate_eligibility(hosts, config);
        const generation::EligibilityResult second =
            generation::evaluate_eligibility(hosts, config);
        CHECK_MSG(generation::canonical_text(first) ==
                      generation::canonical_text(second),
                  "eligibility double-run byte-identical");
        // Reversed input order => identical canonical decisions.
        std::vector<generation::HostInputs> reversed(hosts.rbegin(),
                                                     hosts.rend());
        const generation::EligibilityResult shuffled =
            generation::evaluate_eligibility(reversed, config);
        CHECK_MSG(generation::canonical_text(shuffled) ==
                      generation::canonical_text(first),
                  "eligibility order-independent (shuffled inputs)");
        // Canonical order is hostname-ascending.
        std::vector<std::string> names;
        for (const generation::EligibilityRecord& record : first.decisions) {
            names.push_back(record.hostname);
        }
        CHECK_MSG(std::is_sorted(names.begin(), names.end()),
                  "decisions in hostname-ascending canonical order");
    }
}

// ── R006/R007: offline input adapter over a synthetic snapshot ────────────

catalog::Snapshot synthetic_snapshot(
    const std::vector<std::pair<std::string,
                                std::map<std::string, std::string>>>& rows) {
    catalog::Snapshot snapshot;
    for (const auto& column : catalog::kSnapshotColumns()) {
        snapshot.columns.push_back(std::string(column));
    }
    for (const auto& [hostname, cells] : rows) {
        std::vector<std::string> row(snapshot.columns.size(), std::string());
        row[0] = hostname;
        if (!cells.empty()) {
            // pl_name defaults to "<hostname> b" when not overridden.
            row[1] = hostname + " b";
        }
        for (const auto& [column, value] : cells) {
            for (std::size_t i = 0; i < snapshot.columns.size(); ++i) {
                if (snapshot.columns[i] == column) {
                    row[i] = value;
                    break;
                }
            }
        }
        snapshot.rows.push_back(std::move(row));
    }
    return snapshot;
}

void test_adapter_states() {
    const catalog::Snapshot snapshot = synthetic_snapshot({
        {"Kepler-1007",
         {{"pl_name", "Kepler-1007 b"},
          {"sy_snum", "1"},
          {"sy_pnum", "1"},
          {"st_mass", "0.9"},
          {"pl_rade", "1.5"},
          {"pl_orbsmax", "0.048"},
          {"pl_orbsmaxerr1", "0.002"},
          {"pl_orbper", "5.185"},
          {"pl_orbeccen", "0.0"},
          {"pl_orbincl", "89.94"},
          {"pl_bmasse", "2.67"}}},
        {"Alpha-1",
         {{"sy_snum", "1"},
          {"sy_pnum", "1"},
          {"st_mass", ""}, // missing host mass
          {"pl_rade", "1.5"},
          {"pl_orbsmax", "1.0"},
          {"pl_orbper", "10.0"},
          {"pl_bmasse", "2.0"}}},
        {"Beta-2",
         {{"sy_snum", "1"},
          {"sy_pnum", "1"},
          {"st_mass", "not_a_number"}, // malformed host mass
          {"pl_rade", "1.5"},
          {"pl_orbeccen", "1.5"}, // out of bounds (e < 1 strict)
          {"pl_orbsmax", "2.0"},
          {"pl_bmasse", "2.0"}}},
        {"Gamma-3",
         {{"sy_snum", "1"},
          {"sy_pnum", "1"},
          {"st_mass", "500"},
          {"pl_rade", "1.5"},
          {"pl_orbsmax", "3.0"},
          {"pl_bmasse", "2.0"}}},
    });

    const catalog::SelectionResult selection =
        catalog::select_systems(snapshot, 4);
    CHECK_MSG(selection.ok, "synthetic snapshot selects (reserved + 3 hosts)");
    if (!selection.ok) {
        std::cerr << "selection error: " << selection.error << '\n';
        return;
    }

    generation::GenerationInputs inputs;
    std::string error;
    CHECK_MSG(generation::build_generation_inputs(
                  snapshot, selection, seeded_unit_constants(), inputs, error),
              "adapter builds generation inputs");
    CHECK_MSG(inputs.hosts.size() == 4, "one input host per selected system");
    if (inputs.hosts.size() != 4) {
        return; // indexed accesses below require the full fixture
    }
    // Canonical order: hostname byte-ascending (not selection slot order).
    CHECK_MSG(inputs.hosts[0].hostname == "Alpha-1" &&
                  inputs.hosts[1].hostname == "Beta-2" &&
                  inputs.hosts[2].hostname == "Gamma-3" &&
                  inputs.hosts[3].hostname == "Kepler-1007",
              "hosts canonicalized hostname-ascending");

    const generation::HostInputs& alpha = inputs.hosts[0];
    const generation::HostInputs& beta = inputs.hosts[1];
    const generation::HostInputs& gamma = inputs.hosts[2];
    const generation::HostInputs& kepler = inputs.hosts[3];

    // Value states are explicit: absent != zero (R007).
    CHECK_MSG(alpha.st_mass.state == generation::ValueState::Missing &&
                  !alpha.st_mass.value.has_value(),
              "empty st_mass cell => Missing (never zero)");
    CHECK_MSG(beta.st_mass.state == generation::ValueState::Malformed &&
                  contains(beta.st_mass.note, "malformed"),
              "non-numeric st_mass => Malformed with rejection note");
    CHECK_MSG(gamma.st_mass.state == generation::ValueState::Observed &&
                  gamma.st_mass.value && *gamma.st_mass.value == 500.0 &&
                  gamma.st_mass.unit && *gamma.st_mass.unit == "solar_mass",
              "observed st_mass preserved with unit literal");
    CHECK_MSG(kepler.st_mass.state == generation::ValueState::Observed &&
                  kepler.st_mass.value && *kepler.st_mass.value == 0.9 &&
                  !kepler.st_mass.uncertainty.has_value(),
              "observed st_mass without err1 carries no uncertainty");
    CHECK_MSG(kepler.st_mass.source_observation_key ==
                  "star:Kepler-1007:st_mass",
              "star-scoped source observation key");

    // Kepler-1007 b: every orbital field state/unit/uncertainty/key.
    CHECK_MSG(kepler.planets.size() == 1, "one planet for Kepler-1007");
    if (kepler.planets.size() != 1) {
        return;
    }
    const generation::PlanetInputs& b = kepler.planets[0];
    CHECK_MSG(b.pl_orbsmax.state == generation::ValueState::Observed &&
                  b.pl_orbsmax.value && *b.pl_orbsmax.value == 0.048 &&
                  b.pl_orbsmax.unit && *b.pl_orbsmax.unit == "AU" &&
                  b.pl_orbsmax.uncertainty && *b.pl_orbsmax.uncertainty == 0.002,
              "pl_orbsmax: value + AU unit + D-ERRSIGN sigma preserved");
    CHECK_MSG(b.pl_orbsmax.source_observation_key ==
                  "planet:Kepler-1007 b:pl_orbsmax",
              "planet-scoped source observation key");
    CHECK_MSG(b.pl_orbper.state == generation::ValueState::Observed &&
                  b.pl_orbper.value && *b.pl_orbper.value == 5.185 &&
                  b.pl_orbper.unit && *b.pl_orbper.unit == "day",
              "pl_orbper: value + day unit");
    CHECK_MSG(b.pl_orbeccen.state == generation::ValueState::Observed &&
                  b.pl_orbeccen.value && *b.pl_orbeccen.value == 0.0 &&
                  !b.pl_orbeccen.unit.has_value(),
              "reported e=0 is an observation (unitless column)");
    CHECK_MSG(b.pl_orbincl.state == generation::ValueState::Observed &&
                  b.pl_orbincl.value && *b.pl_orbincl.value == 89.94 &&
                  b.pl_orbincl.unit && *b.pl_orbincl.unit == "deg",
              "pl_orbincl: 89.94 deg preserved verbatim");
    CHECK_MSG(b.pl_bmasse.state == generation::ValueState::Observed &&
                  b.pl_bmasse.value && *b.pl_bmasse.value == 2.67 &&
                  b.pl_bmasse.unit && *b.pl_bmasse.unit == "earth_mass",
              "pl_bmasse: reported M*sin i as published");
    CHECK_MSG(b.pl_orbtper.state == generation::ValueState::Missing &&
                  !b.pl_orbtper.value.has_value(),
              "empty pl_orbtper => Missing (phase anchor absent, not zero)");

    // Beta-2 b: out-of-bounds eccentricity is a property-level rejection.
    CHECK_MSG(beta.planets.size() == 1 &&
                  beta.planets[0].pl_orbeccen.state ==
                      generation::ValueState::Malformed &&
                  contains(beta.planets[0].pl_orbeccen.note, "out_of_bounds"),
              "e >= 1 rejected at property level (value not used, not zeroed)");
    if (beta.planets.size() == 1) {
        CHECK_MSG(beta.planets[0].pl_orbsmax.state ==
                      generation::ValueState::Observed,
                  "one bad property does not poison the rest of the planet");
    }
}

// ── R009–R016: completion — the Kepler-1007 b reference case ──────────────

void test_completion_kepler1007b() {
    const generation::GenerationConfig config = default_config();
    const generation::GenerationConstants constants = seeded_constants();

    generation::GenerationInputs inputs;
    generation::HostInputs host = make_host(
        "Kepler-1007",
        observed(0.55, unit("solar_mass"), "star:Kepler-1007:st_mass"));
    generation::PlanetInputs planet;
    planet.pl_name = "Kepler-1007 b";
    planet.pl_orbsmax = observed(
        0.048, unit("AU"), "planet:Kepler-1007 b:pl_orbsmax");
    planet.pl_orbper = observed(
        5.185002073, unit("day"), "planet:Kepler-1007 b:pl_orbper");
    planet.pl_orbeccen =
        observed(0.0, std::nullopt, "planet:Kepler-1007 b:pl_orbeccen");
    planet.pl_orbincl =
        observed(89.94, unit("deg"), "planet:Kepler-1007 b:pl_orbincl");
    planet.pl_bmasse = observed(
        2.67, unit("earth_mass"), "planet:Kepler-1007 b:pl_bmasse");
    // pl_orbtper stays Missing: no phase anchor in the source.
    host.planets.push_back(planet);
    inputs.hosts.push_back(host);

    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    CHECK_MSG(eligibility.eligible_hostnames.size() == 1,
              "Kepler-1007 fixture eligible");

    const std::vector<generation::OrbitDraft> drafts =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, 12345);
    CHECK_MSG(drafts.size() == 1, "one draft for the eligible planet");
    if (drafts.empty()) {
        return;
    }
    const generation::OrbitDraft& draft = drafts[0];
    CHECK_MSG(draft.state == generation::DraftState::Completed &&
                  draft.reason.empty(),
              "reference case completes");
    CHECK_MSG(draft.epoch_game_us == 0, "epoch_game_us = 0 (R-CMP-EP1)");

    // Observed elements preserved verbatim.
    const double expected_a = 0.048 * constants.astronomical_unit_m;
    CHECK_MSG(draft.semi_major_axis_m == expected_a,
              "observed a preserved verbatim (AU -> m)");
    CHECK_MSG(element(draft, 0).provenance_class ==
                  generation::ProvenanceClass::Observed &&
                  element(draft, 0).source_observation_key &&
                  *element(draft, 0).source_observation_key ==
                      "planet:Kepler-1007 b:pl_orbsmax",
              "a provenance: observed + source key");
    CHECK_MSG(draft.eccentricity == 0.0 &&
                  element(draft, 1).provenance_class ==
                      generation::ProvenanceClass::Observed,
              "reported e=0 preserved as an OBSERVATION (R010)");
    CHECK_MSG(draft.inclination_deg == 89.94 &&
                  element(draft, 2).provenance_class ==
                      generation::ProvenanceClass::Observed &&
                  element(draft, 2).reference_frame ==
                      generation::ReferenceFrame::Sky,
              "89.94 deg preserved verbatim in the sky frame (R012, never "
              "polar-converted)");

    // Generated elements: Omega always, omega because e is observed, and
    // M0 because no phase anchor exists.
    CHECK_MSG(element(draft, 3).provenance_class ==
                  generation::ProvenanceClass::Generated &&
                  element(draft, 3).reference_frame ==
                      generation::ReferenceFrame::UnspecifiedCompletion &&
                  draft.lon_asc_node_deg >= 0.0 && draft.lon_asc_node_deg < 360.0,
              "Omega generated, frame unspecified-completion, in [0,360) "
              "(R013)");
    CHECK_MSG(element(draft, 4).provenance_class ==
                  generation::ProvenanceClass::Generated &&
                  element(draft, 4).reference_frame ==
                      generation::ReferenceFrame::UnspecifiedCompletion,
              "omega generated (observed e=0 does NOT force canonical 0)");
    CHECK_MSG(element(draft, 5).provenance_class ==
                  generation::ProvenanceClass::Generated &&
                  contains(element(draft, 5).assumption_note.value_or(""),
                           "period alone never determines absolute phase"),
              "M0 generated without a Tperi anchor (R011/R015)");
    CHECK_MSG(element(draft, 6).provenance_class ==
                  generation::ProvenanceClass::Derived &&
                  element(draft, 6).formula_id &&
                  *element(draft, 6).formula_id == "R-CMP-EP1",
              "epoch provenance: derived, formula R-CMP-EP1");

    // mu: MU1 relative-orbit inversion (a + P both observed), preserved.
    CHECK_MSG(draft.mu_source == "derived_from_relative_orbit" &&
                  element(draft, 7).provenance_class ==
                      generation::ProvenanceClass::Derived &&
                  element(draft, 7).formula_id &&
                  *element(draft, 7).formula_id == "R-CMP-MU1",
              "mu chain MU1 (R009)");
    const double expected_mu = generation::mu_from_relative_orbit(
        expected_a, 5.185002073 * generation::kSecondsPerDay);
    CHECK_MSG(draft.mu_m3_s2 == expected_mu,
              "mu equals 4*pi^2*a^3/P^2 exactly (same computation)");

    // R-CMP-REC dominant observation: first present in the fixed order.
    CHECK_MSG(draft.dominant_observation_key ==
                  "planet:Kepler-1007 b:pl_orbsmax",
              "dominant observation = pl_orbsmax (first present)");

    // Provenance invariants (R016): 8 records, valid shapes, mixed classes
    // (never wholly observed).
    CHECK_MSG(draft.elements.size() == generation::kElementKeys.size(),
              "exactly one provenance record per element");
    bool shapes_valid = true;
    bool has_observed = false;
    bool has_generated = false;
    for (const generation::ElementProvenance& provenance : draft.elements) {
        shapes_valid = shapes_valid && provenance.valid_shape();
        has_observed = has_observed ||
                       provenance.provenance_class ==
                           generation::ProvenanceClass::Observed;
        has_generated = has_generated ||
                        provenance.provenance_class ==
                            generation::ProvenanceClass::Generated;
    }
    CHECK_MSG(shapes_valid, "all provenance records satisfy the shape CHECKs");
    CHECK_MSG(has_observed && has_generated,
              "reference draft has mixed provenance (never wholly observed)");

    // External R6 re-validation (reuse of the existing validator).
    db::orbit_rules::OrbitView view;
    view.semi_major_axis_m = draft.semi_major_axis_m;
    view.eccentricity = draft.eccentricity;
    view.inclination_deg = draft.inclination_deg;
    view.lon_asc_node_deg = draft.lon_asc_node_deg;
    view.arg_periapsis_deg = draft.arg_periapsis_deg;
    view.mean_anomaly_at_epoch_deg = draft.mean_anomaly_at_epoch_deg;
    view.epoch_game_us = draft.epoch_game_us;
    view.mu_m3_s2 = draft.mu_m3_s2;
    std::vector<db::orbit_rules::Violation> violations;
    db::orbit_rules::validate_orbit_elements(view, violations);
    CHECK_MSG(violations.empty(), "completed draft re-validates under R6");
}

// ── R010/R011/R015/R019/R020: gap + fail-closed paths ─────────────────────

void test_completion_gap_and_fail_closed() {
    const generation::GenerationConfig config = default_config();
    const generation::GenerationConstants constants = seeded_constants();

    // Fixture A: e missing => generated e=0 + canonical omega=0 (R010).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "A-1", observed(1.0, unit("solar_mass"), "star:A-1:st_mass"));
        generation::PlanetInputs planet = make_planet("A-1 b", 1.0, 100.0,
                                                      std::nullopt, std::nullopt,
                                                      std::nullopt, 1.0);
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Completed,
                  "fixture A completes");
        if (drafts.empty()) {
            return;
        }
        const generation::OrbitDraft& draft = drafts[0];
        CHECK_MSG(draft.eccentricity == 0.0 &&
                      element(draft, 1).provenance_class ==
                          generation::ProvenanceClass::Generated &&
                      !element(draft, 1).source_observation_key.has_value() &&
                      !element(draft, 1).formula_id.has_value(),
                  "missing e => generated e=0 assumption (no source/formula)");
        CHECK_MSG(draft.arg_periapsis_deg == config.canonical_omega_deg &&
                      element(draft, 4).provenance_class ==
                          generation::ProvenanceClass::Generated,
                  "canonical omega=0 applies to the generated e=0 assumption "
                  "(R01)");
        CHECK_MSG(element(draft, 2).provenance_class ==
                      generation::ProvenanceClass::Generated &&
                      element(draft, 2).reference_frame ==
                          generation::ReferenceFrame::SystemPlane &&
                      draft.inclination_deg >= 0.0 && draft.inclination_deg < 180.0,
                  "generated inclination: system-plane frame, in [0,180)");
        CHECK_MSG(element(draft, 7).formula_id &&
                      *element(draft, 7).formula_id == "R-CMP-MU1",
                  "a+P observed => MU1");
    }

    // Fixture B: Tperi present => derived M0 + low-quality flag + propagated
    // uncertainty (R015/R019).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "B-1", observed(1.0, unit("solar_mass"), "star:B-1:st_mass"));
        generation::PlanetInputs planet =
            make_planet("B-1 b", 0.05, 10.0, 0.1, 2.0, 2450002.5, 1.0);
        planet.pl_orbtper.uncertainty = 6.0; // > 0.5 * P => low quality
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Completed,
                  "fixture B completes");
        if (drafts.empty()) {
            return;
        }
        const generation::OrbitDraft& draft = drafts[0];
        const double expected_m0 = generation::mean_anomaly_deg_from_tperi(
            config.epoch_anchor_bjd, 2450002.5, 10.0);
        CHECK_MSG(draft.mean_anomaly_at_epoch_deg == expected_m0 &&
                      element(draft, 5).provenance_class ==
                          generation::ProvenanceClass::Derived &&
                      element(draft, 5).formula_id &&
                      *element(draft, 5).formula_id == "R-CMP-M0-1",
                  "Tperi anchor => derived M0 (R-CMP-M0-1), exact value");
        CHECK_MSG(element(draft, 5).uncertainty &&
                      *element(draft, 5).uncertainty == 360.0 * 6.0 / 10.0 &&
                      element(draft, 5).uncertainty_kind &&
                      *element(draft, 5).uncertainty_kind ==
                          "propagated_from_tperi_sigma",
              "Tperi uncertainty propagated to phase");
        bool low_quality_flag = false;
        for (const std::string& flag : draft.flags) {
            low_quality_flag = low_quality_flag ||
                               contains(flag, "low_quality_tperi");
        }
        CHECK_MSG(low_quality_flag,
                  "sigma > fraction*P flagged (value preserved, never "
                  "overwritten)");
    }

    // Fixture C: a missing, P observed => Kepler III derivation + MU2 (R009).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "C-1", observed(1.0, unit("solar_mass"), "star:C-1:st_mass"));
        generation::PlanetInputs planet =
            make_planet("C-1 b", std::nullopt, 365.25, 0.1, 2.0,
                        std::nullopt, 1.0);
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Completed,
                  "fixture C completes");
        if (drafts.empty()) {
            return;
        }
        const generation::OrbitDraft& draft = drafts[0];
        const double mu_mass = generation::mu_from_parent_mass(
            constants.gravitational_constant_m3_kg1_s2,
            1.0 * constants.units.solar_mass_kg,
            1.0 * constants.units.earth_mass_kg);
        const double expected_a = generation::semi_major_axis_from_period(
            mu_mass, 365.25 * generation::kSecondsPerDay);
        CHECK_MSG(draft.semi_major_axis_m == expected_a &&
                      element(draft, 0).provenance_class ==
                          generation::ProvenanceClass::Derived &&
                      element(draft, 0).formula_id &&
                      *element(draft, 0).formula_id == "R-CMP-A2",
              "a derived from P + host mass (R-CMP-A2), exact value");
        CHECK_MSG(draft.mu_source == "derived_from_parent_mass" &&
                      draft.mu_m3_s2 == mu_mass &&
                      element(draft, 7).formula_id &&
                      *element(draft, 7).formula_id == "R-CMP-MU2",
                  "mu chain falls to MU2 when only P observed");
        CHECK_MSG(element(draft, 5).provenance_class ==
                      generation::ProvenanceClass::Generated,
              "no Tperi => M0 generated even with derived a");
        bool p_note = false;
        for (const std::string& note : draft.derived_value_notes) {
            p_note = p_note || contains(note, "R-CMP-P1");
        }
        CHECK_MSG(!p_note, "no P derivation note when P is observed");
    }

    // Fixture D: no scale element at all => Uncompleted, fail closed (R020).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "D-1", observed(1.0, unit("solar_mass"), "star:D-1:st_mass"));
        generation::PlanetInputs planet = make_planet(
            "D-1 b", std::nullopt, std::nullopt, 0.1, 2.0, std::nullopt, 1.0);
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Uncompleted &&
                      contains(drafts[0].reason,
                               generation::kReasonNoScaleElement),
              "neither a nor P => Uncompleted with no_scale_element (no "
              "fabricated scale/mu/phase)");
        if (!drafts.empty()) {
            CHECK_MSG(drafts[0].elements.empty(),
                      "Uncompleted draft carries no fabricated provenance");
        }
    }

    // Fixture E: missing host mass on a manually eligible list => Blocked
    // (completion re-checks; no placeholder exists — R011).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host("E-1", missing());
        generation::PlanetInputs planet =
            make_planet("E-1 b", 1.0, std::nullopt, 0.1, 2.0, std::nullopt, 1.0);
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        generation::EligibilityResult manual;
        manual.eligible_hostnames.push_back("E-1"); // defensive-path fixture
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, manual, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Blocked &&
                      contains(drafts[0].reason,
                               generation::kReasonHostMassUnavailable),
              "P derivation without host mass => Blocked (no placeholder)");
    }

    // Fixture F: unexpected unit literal => Blocked, value never
    // reinterpreted (R019).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "F-1", observed(1.0, unit("solar_mass"), "star:F-1:st_mass"));
        generation::PlanetInputs planet =
            make_planet("F-1 b", 1.0, 100.0, 0.1, 2.0, std::nullopt, 1.0);
        planet.pl_orbper.unit = unit("hr"); // wrong unit literal
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Blocked &&
                      contains(drafts[0].reason,
                               generation::kReasonUnexpectedUnit) &&
                      contains(drafts[0].reason, "pl_orbper"),
              "wrong unit => Blocked unexpected_unit (fail closed)");
    }

    // Fixture G: MU1 vs mass-based mu beyond tolerance => FLAG, values
    // preserved (R019; preservation outranks consistency).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "G-1", observed(1.0, unit("solar_mass"), "star:G-1:st_mass"));
        // a=1 AU, P=365.25 d => central mass ~1 Msun; a 1e5 M_earth planet
        // (~0.3 Msun) makes MU2 differ by >10% from MU1.
        generation::PlanetInputs planet =
            make_planet("G-1 b", 1.0, 365.25, 0.1, 2.0, std::nullopt, 100000.0);
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Completed,
                  "fixture G completes (flag, not block)");
        if (drafts.empty()) {
            return;
        }
        const generation::OrbitDraft& draft = drafts[0];
        const double mu_relative = draft.mu_m3_s2;
        const double mu_mass = generation::mu_from_parent_mass(
            constants.gravitational_constant_m3_kg1_s2,
            constants.units.solar_mass_kg,
            100000.0 * constants.units.earth_mass_kg);
        CHECK_MSG(std::abs(mu_relative - mu_mass) / mu_mass >
                      config.mu_crosscheck_relative_tolerance,
              "fixture really exceeds the cross-check tolerance");
        bool mismatch_flag = false;
        for (const std::string& flag : draft.flags) {
            mismatch_flag =
                mismatch_flag || contains(flag, "mu_crosscheck_mismatch");
        }
        CHECK_MSG(mismatch_flag, "cross-check mismatch flagged");
        const double expected_mu = generation::mu_from_relative_orbit(
            1.0 * constants.astronomical_unit_m,
            365.25 * generation::kSecondsPerDay);
        CHECK_MSG(mu_relative == expected_mu,
              "mu preserved as the MU1 value (flag never overwrites)");
    }

    // Fixture H: observed inclination > 90 deg preserved verbatim (the six
    // snapshot values, e.g. 14 Her b 146.7 — R012).
    {
        generation::GenerationInputs inputs;
        generation::HostInputs host = make_host(
            "H-1", observed(1.0, unit("solar_mass"), "star:H-1:st_mass"));
        generation::PlanetInputs planet =
            make_planet("H-1 b", 1.0, 100.0, 0.1, 146.7, std::nullopt, 1.0);
        host.planets.push_back(planet);
        inputs.hosts.push_back(host);
        const generation::EligibilityResult eligibility =
            generation::evaluate_eligibility(inputs.hosts, config);
        const std::vector<generation::OrbitDraft> drafts =
            generation::complete_observed_orbits(inputs, eligibility, config,
                                                 constants, 7);
        CHECK_MSG(drafts.size() == 1 &&
                      drafts[0].state == generation::DraftState::Completed &&
                      drafts[0].inclination_deg == 146.7 &&
                      element(drafts[0], 2).reference_frame ==
                          generation::ReferenceFrame::Sky &&
                      element(drafts[0], 2).provenance_class ==
                          generation::ProvenanceClass::Observed,
              "observed i=146.7 deg preserved verbatim, frame sky");
    }
}

// ── R018: determinism + seed sensitivity ──────────────────────────────────

void test_completion_determinism() {
    const generation::GenerationConfig config = default_config();
    const generation::GenerationConstants constants = seeded_constants();

    auto build_inputs = [] {
        generation::GenerationInputs inputs;
        const char* names[] = {"Zeta-9", "Alpha-1", "Mid-5"};
        for (const char* name : names) {
            generation::HostInputs host = make_host(
                name,
                observed(1.0, unit("solar_mass"),
                         (std::string("star:") + name + ":st_mass")));
            for (int i = 0; i < 3; ++i) {
                const std::string planet_name =
                    std::string(name) + " " + std::string(1, char('b' + i));
                generation::PlanetInputs planet =
                    make_planet(planet_name, 0.5 + 0.1 * i, 50.0 + 10.0 * i,
                                (i % 2 == 0) ? std::optional<double>{0.05}
                                             : std::nullopt,
                                (i % 3 == 0) ? std::optional<double>{3.0}
                                             : std::nullopt,
                                (i % 2 == 0)
                                    ? std::optional<double>{2450001.0}
                                    : std::nullopt,
                                2.0);
                host.planets.push_back(planet);
            }
            inputs.hosts.push_back(host);
        }
        return inputs;
    };

    const generation::GenerationInputs inputs = build_inputs();
    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    CHECK_MSG(eligibility.eligible_hostnames.size() == 3,
              "determinism fixture: all hosts eligible");

    const std::vector<generation::OrbitDraft> first =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, 20261215);
    const std::vector<generation::OrbitDraft> second =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, 20261215);
    CHECK_MSG(first.size() == 9, "9 drafts (3 hosts x 3 planets)");
    if (first.empty()) {
        return;
    }
    CHECK_MSG(generation::canonical_text(first) ==
                  generation::canonical_text(second),
              "completion double-run byte-identical canonical text");

    // Shuffled input order => identical canonical output (canonicalization
    // sorts before evaluation; output order is hostname/pl_name ascending).
    generation::GenerationInputs reversed(inputs);
    std::reverse(reversed.hosts.begin(), reversed.hosts.end());
    const generation::EligibilityResult reversed_eligibility =
        generation::evaluate_eligibility(reversed.hosts, config);
    CHECK_MSG(reversed_eligibility.eligible_hostnames ==
                  eligibility.eligible_hostnames,
              "shuffled hosts => same canonical eligible list");
    const std::vector<generation::OrbitDraft> shuffled =
        generation::complete_observed_orbits(reversed, reversed_eligibility,
                                             config, constants, 20261215);
    CHECK_MSG(generation::canonical_text(shuffled) ==
                  generation::canonical_text(first),
              "shuffled inputs => byte-identical canonical drafts");

    // Different seed => different generated elements (Omega is always
    // drawn; collision probability is negligible).
    const std::vector<generation::OrbitDraft> other_seed =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, 20261216);
    CHECK_MSG(generation::canonical_text(other_seed) !=
                  generation::canonical_text(first),
              "different seed => different canonical output");

    // Config identity participates in the run context (REQ-007-005).
    CHECK_MSG(contains(first[0].run_context, config.config_identity()) &&
                  contains(first[0].run_context, "seed=20261215"),
              "run context carries config identity + seed");
}

// ── R017/R018: canonical text + provenance vocabulary contract ────────────

void test_canonical_and_vocabulary() {
    // Escaping: identity content can never forge record boundaries.
    CHECK(generation::escape_identity("plain") == "plain");
    CHECK(generation::escape_identity("a\\b") == "a\\\\b");
    CHECK(generation::escape_identity("x\ny") == "x\\x0Ay");
    CHECK(generation::escape_identity("\xC3\xA9") == "\\xC3\\xA9");

    // Vocabulary tokens match the proposed DDL enums (schema-review §6.3).
    CHECK(generation::to_string(generation::ProvenanceClass::Observed) ==
          "observed");
    CHECK(generation::to_string(generation::ProvenanceClass::Derived) ==
          "derived");
    CHECK(generation::to_string(generation::ProvenanceClass::Estimated) ==
          "estimated");
    CHECK(generation::to_string(generation::ProvenanceClass::Generated) ==
          "generated");
    CHECK(generation::to_string(generation::ReferenceFrame::Sky) == "sky");
    CHECK(generation::to_string(generation::ReferenceFrame::SystemPlane) ==
          "system_plane");
    CHECK(generation::to_string(generation::ReferenceFrame::UnspecifiedCompletion) ==
          "unspecified-completion");
    CHECK(generation::to_string(generation::ReferenceFrame::NotApplicable) ==
          "n/a");
    CHECK(generation::to_string(generation::DraftState::Completed) ==
          "completed");
    CHECK(generation::to_string(generation::DraftState::Uncompleted) ==
          "uncompleted");
    CHECK(generation::to_string(generation::DraftState::Blocked) ==
          "blocked");

    // Provenance shape CHECKs fail closed on invalid combinations.
    generation::ElementProvenance observed_record;
    observed_record.provenance_class = generation::ProvenanceClass::Observed;
    CHECK_MSG(!observed_record.valid_shape(),
              "observed without source key invalid");
    observed_record.source_observation_key = "planet:X b:pl_orbper";
    CHECK(observed_record.valid_shape());
    generation::ElementProvenance derived_record;
    derived_record.provenance_class = generation::ProvenanceClass::Derived;
    CHECK_MSG(!derived_record.valid_shape(),
              "derived without formula invalid");
    derived_record.formula_id = "R-CMP-MU1";
    CHECK(derived_record.valid_shape());
    generation::ElementProvenance generated_record;
    generated_record.provenance_class = generation::ProvenanceClass::Generated;
    CHECK(generated_record.valid_shape());
    generated_record.formula_id = "R-CMP-OM1";
    CHECK_MSG(!generated_record.valid_shape(),
              "generated with formula invalid");

    // Fixed field order + shortest-round-trip doubles.
    generation::OrbitDraft draft;
    draft.planet = "X b";
    draft.system = "X";
    draft.state = generation::DraftState::Completed;
    draft.semi_major_axis_m = 0.1;
    const std::string text = generation::canonical_text(draft);
    const auto values_pos = text.find("values|");
    const auto context_pos = text.find("context|");
    CHECK_MSG(values_pos != std::string::npos &&
                  context_pos != std::string::npos && values_pos < context_pos,
              "canonical field order fixed (values before context)");
    CHECK_MSG(contains(text, "semi_major_axis_m=0.1"),
              "doubles rendered shortest-round-trip");
    double parsed = 0;
    const std::string rendered = "0.1";
    const auto result =
        std::from_chars(rendered.data(), rendered.data() + rendered.size(),
                        parsed);
    CHECK_MSG(result.ec == std::errc{} && parsed == 0.1,
              "rendered doubles round-trip exactly");
    // Identity escaping reaches the canonical text.
    draft.planet = "bad\nname";
    CHECK_MSG(contains(generation::canonical_text(draft),
                       "planet=bad\\x0Aname"),
              "identities escaped in canonical text");
}

// ── main ───────────────────────────────────────────────────────────────────

int main() {
    test_rng_golden_vectors();
    test_orbital_math_golden_vectors();
    test_config();
    test_eligibility_rules();
    test_adapter_states();
    test_completion_kepler1007b();
    test_completion_gap_and_fail_closed();
    test_completion_determinism();
    test_canonical_and_vocabulary();

    std::cout << (g_checks - g_failures) << "/" << g_checks
              << " checks passed\n";
    if (g_failures != 0) {
        std::cerr << g_failures << " check(s) FAILED\n";
        return 1;
    }
    std::cout << "ALL GENERATION CHECKS PASSED\n";
    return 0;
}