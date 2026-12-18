// Kepler-1007 snapshot generation ACCEPTANCE test (K1007-007 Phase 2).
//
// CTest name: kepler_snapshot_generation_acceptance (registered through the
// CMake script tests/snapshot_generation_acceptance.cmake, which verifies
// the compressed-artifact pin, decompresses the COMMITTED K1007-004
// artifact into the build tree, verifies the uncompressed pin, and then
// runs this binary on the decompressed CSV — offline, read-only).
//
// This binary re-verifies the uncompressed pin itself (bytes + sha256, via
// the repository's own catalog::Sha256), then exercises the full pure
// pipeline over the REAL pinned snapshot bytes:
//
//   parse (73 columns, 6477 rows) -> select 101 systems -> adapter inputs
//   -> eligibility (99 eligible / 2 excluded with the two known hosts,
//      both host_mass_unavailable — the no-placeholder rule made observable)
//   -> completion drafts (213 Completed / 0 Uncompleted / 0 Blocked)
//   -> per-property Observed counts, R6 re-validation, provenance shape
//      invariants, the six >90 deg observed sky inclinations, the
//      Kepler-1007 b reference case, flag inventory, determinism
//      (double-run + shuffled-input byte-identical canonical text) and the
//      pinned canonical sha256 evidence hashes.
//
// Every figure below was measured from the committed artifact bytes
// (assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz) before
// being pinned; see assignments/K1007-007/evidence/verification.md.
// The canonical-hash pins fix seed=20261215, the default v1 config, and
// this platform's IEEE-754 behavior (verified identical at -O0 and -O2;
// the project targets baseline x86-64, so no FMA contraction applies).
//
// No database, no network, no environment dependency, no assert (all
// checks remain active in Release). Usage: <binary> <snapshot.csv>.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/normalize.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/tap_query.hpp"
#include "db/orbit_rules.hpp"
#include "generation/canonical.hpp"
#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"
#include "generation/orbital_math.hpp"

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

// ── Pinned artifact identity (K1007-004 committed artifact) ──────────────

constexpr std::uint64_t kExpectedCsvBytes = 15296268ULL;
constexpr const char* kExpectedCsvSha256 =
    "0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c";
constexpr long long kExpectedDataRows = 6477;
constexpr std::size_t kExpectedSelectedSystems = 101;
constexpr std::size_t kExpectedSelectionRejections = 218;

// ── Pinned pipeline results (measured from the real bytes) ───────────────

constexpr std::size_t kExpectedHosts = 101;
constexpr std::size_t kExpectedPlanets = 215;
constexpr std::size_t kExpectedEligible = 99;
constexpr std::size_t kExpectedExcluded = 2;
constexpr std::size_t kExpectedDrafts = 213;
constexpr std::uint64_t kPinnedSeed = 20261215;

// The two hosts excluded for missing st_mass (the no-placeholder rule):
// their planets must NOT appear in the draft output at all.
const std::set<std::string> kExcludedHostnames = {
    "2MASS J11011926-7732383", "2MASS J16262785-2625152"};

// Per-property Observed counts over the selected snapshot (all 101 hosts /
// 215 planets as fed to the adapter):
constexpr std::size_t kObservedStMass = 99;
constexpr std::size_t kObservedOrbper = 197;
constexpr std::size_t kObservedOrbsmax = 198;
constexpr std::size_t kObservedOrbeccen = 178;
constexpr std::size_t kObservedOrbtper = 77;
constexpr std::size_t kObservedOrbincl = 117;
constexpr std::size_t kObservedBmasse = 215;

// Draft-level invariants:
constexpr std::size_t kExpectedR6Violations = 0;
constexpr std::size_t kExpectedEpochNonzero = 0;
constexpr std::size_t kExpectedShapeWrong = 0;
constexpr std::size_t kExpectedDraftsWithoutObserved = 13; // legitimate:
// planets whose only observed inputs do not map onto one of the eight
// orbital elements (e.g. period-only planets derive a via R-CMP-A2).
constexpr std::size_t kExpectedFlagTotal = 22;
constexpr std::size_t kExpectedMuMismatchFlags = 21;
constexpr std::size_t kExpectedLowQualityTperiFlags = 1;
constexpr std::size_t kExpectedMalformedSelected = 0;

// Canonical-text evidence hashes (same-platform contract, see header):
constexpr const char* kExpectedDraftsCanonicalSha256 =
    "0b27f26b1d2bf341520d8f08310d814fe83671e0c7371a7195a19613abf6a0a5";
constexpr std::size_t kExpectedDraftsCanonicalLen = 606978;
constexpr const char* kExpectedEligibilityCanonicalSha256 =
    "d959ce70a3197810a0e63b2ddadb0894b3c0585eef759884c7c2a4c4a77c16d6";
constexpr std::size_t kExpectedEligibilityCanonicalLen = 30227;

// The six observed sky inclinations above 90 degrees (R012: preserved
// verbatim, never polar-converted), as (system, planet, inclination):
struct InclinationFact {
    const char* system;
    const char* planet;
    double inclination_deg;
};
const std::vector<InclinationFact> kObservedInclinationsAbove90 = {
    {"14 Her", "14 Her b", 146.7},
    {"14 Her", "HD 145675 c", 116.3},
    {"51 Eri", "51 Eri b", 141.0},
    {"HD 181433", "HD 181433 c", 111.0},
    {"HD 181433", "HD 181433 d", 164.5},
    {"HIP 41378", "HIP 41378 g", 95.0},
};

// ── Seeded constants (offline copies of migrations/V001__foundation.sql
// seed values — the pure core injects them; this test never reads the DB) ─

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

// ── Small helpers ─────────────────────────────────────────────────────────

const generation::ElementProvenance* find_element(const generation::OrbitDraft&
                                                      draft,
                                                  std::string_view key) {
    for (const generation::ElementProvenance& element : draft.elements) {
        if (element.element_key == key) {
            return &element;
        }
    }
    return nullptr;
}

const generation::OrbitDraft* find_draft(const std::vector<generation::OrbitDraft>&
                                             drafts,
                                         const std::string& system,
                                         const std::string& planet) {
    for (const generation::OrbitDraft& draft : drafts) {
        if (draft.system == system && draft.planet == planet) {
            return &draft;
        }
    }
    return nullptr;
}

bool near(double actual, double expected, double relative_tolerance) {
    return std::abs(actual - expected) <=
           relative_tolerance * std::max(std::abs(actual), std::abs(expected));
}

// ── The acceptance run ────────────────────────────────────────────────────

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: " << argv[0]
                  << " <decompressed pscomppars snapshot csv>\n"
                  << "(registered through snapshot_generation_acceptance.cmake,"
                  << " which decompresses the committed K1007-004 artifact)\n";
        return 2;
    }

    // 1) Load the decompressed snapshot and re-verify the uncompressed pin.
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::cerr << "cannot open snapshot: " << argv[1] << '\n';
        return 2;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    CHECK_MSG(text.size() == kExpectedCsvBytes,
              "snapshot byte count matches the K1007-004 pin");
    if (text.size() != kExpectedCsvBytes) {
        std::cerr << "snapshot size " << text.size() << " != "
                  << kExpectedCsvBytes << '\n';
        return 1;
    }
    const std::string csv_sha256 = catalog::Sha256::hex_of(text);
    CHECK_MSG(csv_sha256 == kExpectedCsvSha256,
              "snapshot sha256 matches the K1007-004 uncompressed pin");
    if (csv_sha256 != kExpectedCsvSha256) {
        std::cerr << "snapshot sha256 " << csv_sha256 << " != "
                  << kExpectedCsvSha256 << '\n';
        return 1;
    }

    // 2) Strict parse against the pinned 73-column contract.
    catalog::Snapshot snapshot;
    std::string error;
    CHECK_MSG(catalog::parse_snapshot_csv(
                  text, catalog::kSnapshotColumns(), kExpectedDataRows,
                  snapshot, error),
              "snapshot parses strictly (" + error + ")");
    if (!error.empty()) {
        std::cerr << "parse failed: " << error << '\n';
        return 1;
    }
    CHECK_MSG(snapshot.rows.size() == static_cast<std::size_t>(kExpectedDataRows) &&
                  snapshot.columns.size() == catalog::kSnapshotColumns().size(),
              "6477 data rows x 73 pinned columns");

    // 3) Deterministic selection (same code path as the importer's read side).
    const catalog::SelectionResult selection =
        catalog::select_systems(snapshot, static_cast<std::size_t>(
                                              kExpectedSelectedSystems));
    CHECK_MSG(selection.ok, "selection succeeds over the real snapshot");
    if (!selection.ok) {
        std::cerr << "selection error: " << selection.error << '\n';
        return 1;
    }
    CHECK_MSG(selection.systems.size() == kExpectedSelectedSystems,
              "101 selected systems");
    CHECK_MSG(selection.rejections.size() == kExpectedSelectionRejections,
              "218 selection rejections (pinned)");

    // 4) Offline input adapter over the selected systems.
    generation::GenerationInputs inputs;
    CHECK_MSG(generation::build_generation_inputs(
                  snapshot, selection, seeded_unit_constants(), inputs, error),
              "adapter builds generation inputs (" + error + ")");
    if (!error.empty()) {
        std::cerr << "adapter failed: " << error << '\n';
        return 1;
    }
    std::size_t planets_total = 0;
    for (const generation::HostInputs& host : inputs.hosts) {
        planets_total += host.planets.size();
    }
    CHECK_MSG(inputs.hosts.size() == kExpectedHosts &&
                  planets_total == kExpectedPlanets,
              "101 input hosts carrying 215 planets");

    // 5) Eligibility: 99 eligible / 2 excluded, both for missing st_mass.
    const generation::GenerationConfig config = default_config();
    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    CHECK_MSG(eligibility.decisions.size() == kExpectedHosts,
              "one eligibility record per selected host (never deleted)");
    CHECK_MSG(eligibility.eligible_hostnames.size() == kExpectedEligible,
              "99 eligible hosts (pinned)");
    std::vector<generation::EligibilityRecord> excluded;
    for (const generation::EligibilityRecord& record : eligibility.decisions) {
        if (record.decision == generation::EligibilityDecision::Excluded) {
            excluded.push_back(record);
        }
    }
    CHECK_MSG(excluded.size() == kExpectedExcluded,
              "exactly 2 excluded hosts (pinned)");
    std::set<std::string> excluded_names;
    for (const generation::EligibilityRecord& record : excluded) {
        excluded_names.insert(record.hostname);
    }
    CHECK_MSG(excluded_names == kExcludedHostnames,
              "the two excluded hosts are the two known st_mass-missing systems");
    bool excluded_fail_closed = !excluded.empty();
    for (const generation::EligibilityRecord& record : excluded) {
        excluded_fail_closed =
            excluded_fail_closed &&
            record.reason_code == generation::kReasonHostMassUnavailable &&
            record.reason_detail.find("placeholder") != std::string::npos;
    }
    CHECK_MSG(excluded_fail_closed,
              "both exclusions are host_mass_unavailable naming the "
              "no-placeholder rule");
    CHECK_MSG(std::is_sorted(eligibility.eligible_hostnames.begin(),
                             eligibility.eligible_hostnames.end()),
              "eligible hostnames in canonical ascending order");

    // 6) Completion over the eligible hosts.
    const generation::GenerationConstants constants = seeded_constants();
    const std::vector<generation::OrbitDraft> drafts =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, kPinnedSeed);
    CHECK_MSG(drafts.size() == kExpectedDrafts, "213 drafts (pinned)");
    std::size_t completed = 0;
    std::size_t uncompleted = 0;
    std::size_t blocked = 0;
    for (const generation::OrbitDraft& draft : drafts) {
        if (draft.state == generation::DraftState::Completed) {
            ++completed;
        } else if (draft.state == generation::DraftState::Uncompleted) {
            ++uncompleted;
        } else {
            ++blocked;
        }
    }
    CHECK_MSG(completed == kExpectedDrafts && uncompleted == 0 &&
                  blocked == 0,
              "213 Completed / 0 Uncompleted / 0 Blocked (pinned)");

    // The excluded systems must produce NO drafts at all (no fabricated
    // orbit for a system the eligibility gate rejected):
    bool no_draft_for_excluded = true;
    for (const generation::OrbitDraft& draft : drafts) {
        no_draft_for_excluded =
            no_draft_for_excluded && !kExcludedHostnames.count(draft.system);
    }
    CHECK_MSG(no_draft_for_excluded,
              "no drafts exist for the excluded hosts (gate is real)");

    // 7) Per-property Observed counts over the adapter inputs.
    std::size_t c_stmass = 0;
    std::size_t c_orbper = 0;
    std::size_t c_orbsmax = 0;
    std::size_t c_orbeccen = 0;
    std::size_t c_orbtper = 0;
    std::size_t c_orbincl = 0;
    std::size_t c_bmasse = 0;
    std::size_t c_malformed = 0;
    for (const generation::HostInputs& host : inputs.hosts) {
        if (host.st_mass.state == generation::ValueState::Observed) {
            ++c_stmass;
        }
        if (host.st_mass.state == generation::ValueState::Malformed) {
            ++c_malformed;
        }
        for (const generation::PlanetInputs& planet : host.planets) {
            if (planet.pl_orbper.state == generation::ValueState::Observed) {
                ++c_orbper;
            }
            if (planet.pl_orbsmax.state == generation::ValueState::Observed) {
                ++c_orbsmax;
            }
            if (planet.pl_orbeccen.state == generation::ValueState::Observed) {
                ++c_orbeccen;
            }
            if (planet.pl_orbtper.state == generation::ValueState::Observed) {
                ++c_orbtper;
            }
            if (planet.pl_orbincl.state == generation::ValueState::Observed) {
                ++c_orbincl;
            }
            if (planet.pl_bmasse.state == generation::ValueState::Observed) {
                ++c_bmasse;
            }
            for (const generation::ObservedValue* value : {
                     &planet.pl_orbper, &planet.pl_orbsmax,
                     &planet.pl_orbeccen, &planet.pl_orbtper,
                     &planet.pl_orbincl, &planet.pl_bmasse}) {
                if (value->state == generation::ValueState::Malformed) {
                    ++c_malformed;
                }
            }
        }
    }
    CHECK_MSG(c_stmass == kObservedStMass && c_orbper == kObservedOrbper &&
                  c_orbsmax == kObservedOrbsmax &&
                  c_orbeccen == kObservedOrbeccen &&
                  c_orbtper == kObservedOrbtper &&
                  c_orbincl == kObservedOrbincl && c_bmasse == kObservedBmasse,
              "per-property Observed counts match the pinned figures "
              "(99/197/198/178/77/117/215)");
    CHECK_MSG(c_malformed == kExpectedMalformedSelected,
              "zero malformed properties among the selected rows (pinned)");

    // 8) Draft-level invariants: shape, epoch, R6 re-validation, flags.
    std::size_t r6_violations = 0;
    std::size_t epoch_nonzero = 0;
    std::size_t element_count_wrong = 0;
    std::size_t shape_wrong = 0;
    std::size_t without_observed = 0;
    std::size_t flag_total = 0;
    std::size_t mu_mismatch_flags = 0;
    std::size_t low_quality_tperi_flags = 0;
    for (const generation::OrbitDraft& draft : drafts) {
        if (draft.epoch_game_us != 0) {
            ++epoch_nonzero;
        }
        if (draft.elements.size() != generation::kElementKeys.size()) {
            ++element_count_wrong;
        }
        bool has_observed = false;
        for (const generation::ElementProvenance& element : draft.elements) {
            if (!element.valid_shape()) {
                ++shape_wrong;
            }
            has_observed = has_observed ||
                           element.provenance_class ==
                               generation::ProvenanceClass::Observed;
        }
        if (!has_observed) {
            ++without_observed;
        }
        for (const std::string& flag : draft.flags) {
            ++flag_total;
            if (flag.find("mu_crosscheck_mismatch") != std::string::npos) {
                ++mu_mismatch_flags;
            }
            if (flag.find("low_quality_tperi") != std::string::npos) {
                ++low_quality_tperi_flags;
            }
        }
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
        r6_violations += violations.size();
    }
    CHECK_MSG(r6_violations == kExpectedR6Violations,
              "every draft re-validates under the existing R6 validator");
    CHECK_MSG(epoch_nonzero == kExpectedEpochNonzero,
              "epoch_game_us = 0 for every draft (R-CMP-EP1)");
    CHECK_MSG(element_count_wrong == 0 && shape_wrong == 0,
              "8 provenance records per draft, all valid_shape");
    CHECK_MSG(without_observed == kExpectedDraftsWithoutObserved,
              "drafts with no observed element match the pinned count");
    CHECK_MSG(flag_total == kExpectedFlagTotal &&
                  mu_mismatch_flags == kExpectedMuMismatchFlags &&
                  low_quality_tperi_flags == kExpectedLowQualityTperiFlags,
              "flag inventory matches the pinned figures (22/21/1)");

    // 9) Inclinations above 90 degrees: the six observed ones stay in the
    // sky frame verbatim; generated ones live in the system-plane frame.
    std::map<std::string, double> observed_above90;
    std::size_t generated_above90 = 0;
    for (const generation::OrbitDraft& draft : drafts) {
        if (draft.inclination_deg <= 90.0) {
            continue;
        }
        const generation::ElementProvenance* inclination =
            find_element(draft, "inclination_deg");
        if (inclination == nullptr) {
            continue;
        }
        if (inclination->provenance_class ==
            generation::ProvenanceClass::Observed) {
            CHECK_MSG(inclination->reference_frame ==
                          generation::ReferenceFrame::Sky,
                      "observed i>90 keeps the sky frame: " + draft.system +
                          " " + draft.planet);
            observed_above90[draft.system + " " + draft.planet] =
                draft.inclination_deg;
        } else {
            ++generated_above90;
            CHECK_MSG(inclination->reference_frame ==
                          generation::ReferenceFrame::SystemPlane,
                      "generated i>90 uses the system-plane frame: " +
                          draft.system + " " + draft.planet);
        }
    }
    CHECK_MSG(observed_above90.size() == kObservedInclinationsAbove90.size(),
              "exactly the six known observed i>90 planets");
    for (const InclinationFact& fact : kObservedInclinationsAbove90) {
        const std::string key = std::string(fact.system) + " " + fact.planet;
        const auto found = observed_above90.find(key);
        CHECK_MSG(found != observed_above90.end() &&
                      near(found->second, fact.inclination_deg, 1e-12),
                  std::string("observed i>90 preserved verbatim: ") + key +
                      " = " + std::to_string(fact.inclination_deg));
    }

    // 10) The Kepler-1007 b reference case over the real bytes.
    const generation::OrbitDraft* kepler_b =
        find_draft(drafts, "Kepler-1007", "Kepler-1007 b");
    CHECK_MSG(kepler_b != nullptr, "Kepler-1007 b draft exists");
    if (kepler_b != nullptr) {
        const generation::OrbitDraft& draft = *kepler_b;
        CHECK_MSG(draft.state == generation::DraftState::Completed,
                  "Kepler-1007 b completes from real snapshot bytes");
        const double expected_a =
            0.048 * constants.astronomical_unit_m; // observed a, verbatim
        CHECK_MSG(near(draft.semi_major_axis_m, expected_a, 1e-12),
                  "Kepler-1007 b a = 0.048 AU preserved verbatim");
        CHECK_MSG(draft.eccentricity == 0.0,
                  "Kepler-1007 b reported e=0 preserved");
        const generation::ElementProvenance* e_element =
            find_element(draft, "eccentricity");
        CHECK_MSG(e_element != nullptr &&
                      e_element->provenance_class ==
                          generation::ProvenanceClass::Observed &&
                      e_element->source_observation_key &&
                      *e_element->source_observation_key ==
                          "planet:Kepler-1007 b:pl_orbeccen",
                  "reported e=0 is an OBSERVATION with its source key "
                  "(not the generated-e=0 assumption)");
        CHECK_MSG(near(draft.inclination_deg, 89.94, 1e-9),
                  "Kepler-1007 b i=89.94 deg preserved verbatim");
        const generation::ElementProvenance* i_element =
            find_element(draft, "inclination_deg");
        CHECK_MSG(i_element != nullptr &&
                      i_element->provenance_class ==
                          generation::ProvenanceClass::Observed &&
                      i_element->reference_frame ==
                          generation::ReferenceFrame::Sky,
                  "Kepler-1007 b inclination: observed, sky frame");
        const generation::ElementProvenance* omega_element =
            find_element(draft, "lon_asc_node_deg");
        const generation::ElementProvenance* arg_element =
            find_element(draft, "arg_periapsis_deg");
        const generation::ElementProvenance* m0_element =
            find_element(draft, "mean_anomaly_at_epoch_deg");
        CHECK_MSG(omega_element &&
                      omega_element->provenance_class ==
                          generation::ProvenanceClass::Generated &&
                      omega_element->reference_frame ==
                          generation::ReferenceFrame::UnspecifiedCompletion,
                  "Kepler-1007 b Omega generated, frame unspecified-completion");
        CHECK_MSG(arg_element &&
                      arg_element->provenance_class ==
                          generation::ProvenanceClass::Generated,
                  "Kepler-1007 b omega generated (observed e=0 does not "
                  "force canonical 0)");
        CHECK_MSG(m0_element &&
                      m0_element->provenance_class ==
                          generation::ProvenanceClass::Generated,
                  "Kepler-1007 b M0 generated (no phase anchor in source)");
        const generation::ElementProvenance* mu_element =
            find_element(draft, "mu_m3_s2");
        CHECK_MSG(draft.mu_source == "derived_from_relative_orbit" &&
                      mu_element &&
                      mu_element->provenance_class ==
                          generation::ProvenanceClass::Derived &&
                      mu_element->formula_id &&
                      *mu_element->formula_id == "R-CMP-MU1",
                  "Kepler-1007 b mu via MU1 relative-orbit inversion");
        const double expected_mu = generation::mu_from_relative_orbit(
            expected_a, 5.185002073 * generation::kSecondsPerDay);
        CHECK_MSG(draft.mu_m3_s2 == expected_mu,
                  "Kepler-1007 b mu equals 4*pi^2*a^3/P^2 exactly");
        CHECK_MSG(draft.epoch_game_us == 0, "Kepler-1007 b epoch_game_us = 0");
        CHECK_MSG(draft.dominant_observation_key ==
                      "planet:Kepler-1007 b:pl_orbsmax",
                  "Kepler-1007 b dominant observation is pl_orbsmax");
    }

    // 11) Determinism + pinned canonical evidence hashes.
    const std::string first_text = generation::canonical_text(drafts);
    const std::vector<generation::OrbitDraft> second =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, kPinnedSeed);
    CHECK_MSG(generation::canonical_text(second) == first_text,
              "double-run byte-identical canonical draft text");

    generation::GenerationInputs reversed(inputs);
    std::reverse(reversed.hosts.begin(), reversed.hosts.end());
    const generation::EligibilityResult reversed_eligibility =
        generation::evaluate_eligibility(reversed.hosts, config);
    const std::vector<generation::OrbitDraft> shuffled =
        generation::complete_observed_orbits(reversed, reversed_eligibility,
                                             config, constants, kPinnedSeed);
    CHECK_MSG(generation::canonical_text(shuffled) == first_text,
              "shuffled-input byte-identical canonical draft text");

    const std::string drafts_sha = catalog::Sha256::hex_of(first_text);
    CHECK_MSG(drafts_sha == kExpectedDraftsCanonicalSha256 &&
                  first_text.size() == kExpectedDraftsCanonicalLen,
              "canonical drafts hash + length match the pinned evidence "
              "values (same-platform contract)");
    const std::string elig_text = generation::canonical_text(eligibility);
    const std::string elig_sha = catalog::Sha256::hex_of(elig_text);
    CHECK_MSG(elig_sha == kExpectedEligibilityCanonicalSha256 &&
                  elig_text.size() == kExpectedEligibilityCanonicalLen,
              "canonical eligibility hash + length match the pinned evidence "
              "values (same-platform contract)");

    // ── Summary ───────────────────────────────────────────────────────────
    std::cout << (g_checks - g_failures) << "/" << g_checks
              << " checks passed\n";
    if (g_failures != 0) {
        std::cerr << g_failures << " check(s) FAILED\n";
        return 1;
    }
    std::cout << "SNAPSHOT ACCEPTANCE: ALL CHECKS PASSED\n";
    return 0;
}
