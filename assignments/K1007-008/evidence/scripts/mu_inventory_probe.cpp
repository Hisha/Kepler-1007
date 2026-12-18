// K1007-008 Phase 1 scratch diagnostic probe (EVIDENCE SCRIPT — not part of
// the production build).
//
// Runs the existing pure K1007-007 pipeline over the REAL pinned K1007-004
// snapshot bytes and emits a stable per-planet diagnostic inventory (CSV)
// covering, for every draft:
//   - NASA host/planet identifiers + catalog context (sy_snum, sy_pnum,
//     discoverymethod, disc_year);
//   - observed a (AU + sigma), P (day + sigma), stellar mass (M_sun + sigma),
//     planet mass M*sin i (M_earth + sigma), with units;
//   - mu from relative-orbit inversion (R-CMP-MU1) and from parent mass
//     (R-CMP-MU2), absolute and relative difference, the exact configured
//     threshold and whether the mismatch flag fired;
//   - selected mu + its provenance/source;
//   - observed inclination/eccentricity/Tperi (+ sigmas) and the source
//     reflink columns (st_mass_reflink, pl_orbsmax_reflink, pl_orbper_reflink,
//     pl_bmasse_reflink, pl_orbincl_reflink) for the mixed-source audit;
//   - all draft flags and derived-value notes.
//
// Read-only: verifies the uncompressed pin itself, then parses/selects/adapts/
// completes in memory. No database, no network, no writes except the CSV
// path given on the command line.
//
// Build (from repo root):
//   g++ -std=c++20 -O2 -I src \
//     assignments/K1007-008/evidence/scripts/mu_inventory_probe.cpp \
//     src/generation/observations.cpp src/generation/eligibility.cpp \
//     src/generation/completion.cpp src/catalog/csv_parser.cpp \
//     src/catalog/normalize.cpp src/catalog/selection.cpp \
//     src/db/orbit_rules.cpp -o /tmp/opencode/mu_inventory_probe
//
// Usage: mu_inventory_probe <snapshot.csv> <out.csv>

#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/normalize.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/tap_query.hpp"
#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"
#include "generation/orbital_math.hpp"

using namespace kepler;

namespace {

constexpr std::uint64_t kExpectedCsvBytes = 15296268ULL;
constexpr const char* kExpectedCsvSha256 =
    "0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c";
constexpr long long kExpectedDataRows = 6477;
constexpr std::size_t kExpectedSelectedSystems = 101;
constexpr std::uint64_t kPinnedSeed = 20261215;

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

// CSV field escaping (RFC 4180 subset: quote when the field contains a
// comma, quote, CR or LF; double embedded quotes).
std::string csv_field(const std::string& value) {
    if (value.find_first_of(",\"\r\n") == std::string::npos) {
        return value;
    }
    std::string out = "\"";
    for (char c : value) {
        if (c == '"') {
            out += '"';
        }
        out += c;
    }
    out += '"';
    return out;
}

std::string fmt_opt(const std::optional<double>& value) {
    return value ? std::format("{}", *value) : std::string{};
}

std::string fmt_opt(const std::optional<std::string>& value) {
    return value.value_or(std::string{});
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: " << argv[0] << " <snapshot.csv> <out.csv>\n";
        return 2;
    }

    // 1) Load + re-verify the uncompressed pin (fail closed).
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::cerr << "cannot open snapshot: " << argv[1] << '\n';
        return 2;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    const std::string text = buffer.str();
    if (text.size() != kExpectedCsvBytes) {
        std::cerr << "FAILED: snapshot byte count " << text.size()
                  << " != " << kExpectedCsvBytes << '\n';
        return 1;
    }
    const std::string csv_sha256 = catalog::Sha256::hex_of(text);
    if (csv_sha256 != kExpectedCsvSha256) {
        std::cerr << "FAILED: snapshot sha256 mismatch: " << csv_sha256
                  << '\n';
        return 1;
    }

    // 2) Strict parse + deterministic selection + adapter.
    catalog::Snapshot snapshot;
    std::string error;
    if (!catalog::parse_snapshot_csv(text, catalog::kSnapshotColumns(),
                                     kExpectedDataRows, snapshot, error)) {
        std::cerr << "FAILED: parse: " << error << '\n';
        return 1;
    }
    const catalog::SelectionResult selection =
        catalog::select_systems(snapshot, kExpectedSelectedSystems);
    if (!selection.ok) {
        std::cerr << "FAILED: selection: " << selection.error << '\n';
        return 1;
    }
    generation::GenerationInputs inputs;
    if (!generation::build_generation_inputs(snapshot, selection,
                                             seeded_unit_constants(), inputs,
                                             error)) {
        std::cerr << "FAILED: adapter: " << error << '\n';
        return 1;
    }

    // 3) Eligibility + completion (default v1 config, pinned seed).
    const generation::GenerationConfig config;
    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    const generation::GenerationConstants constants = seeded_constants();
    const std::vector<generation::OrbitDraft> drafts =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, kPinnedSeed);

    // 4) Raw-row lookup for the reflink/context columns.
    const int idx_hostname =
        catalog::column_index(snapshot, "hostname");
    const int idx_plname = catalog::column_index(snapshot, "pl_name");
    std::map<std::string, const std::vector<std::string>*> row_by_plname;
    for (const std::vector<std::string>& row : snapshot.rows) {
        row_by_plname.emplace(row[idx_plname], &row);
    }
    auto raw = [&](const std::string& pl_name, std::string_view column) {
        const auto it = row_by_plname.find(pl_name);
        if (it == row_by_plname.end()) {
            return std::string{};
        }
        const int index = catalog::column_index(snapshot, column);
        if (index < 0) {
            return std::string{};
        }
        return (*it->second)[static_cast<std::size_t>(index)];
    };

    // Host lookup for st_mass + eligibility decisions.
    std::map<std::string, const generation::HostInputs*> host_by_name;
    for (const generation::HostInputs& host : inputs.hosts) {
        host_by_name.emplace(host.hostname, &host);
    }
    std::map<std::string, const generation::EligibilityRecord*> decision_by_host;
    for (const generation::EligibilityRecord& record : eligibility.decisions) {
        decision_by_host.emplace(record.hostname, &record);
    }

    // 5) Emit the inventory CSV.
    std::ofstream out(argv[2], std::ios::binary);
    if (!out) {
        std::cerr << "cannot open output: " << argv[2] << '\n';
        return 2;
    }
    out << "system,planet,state,mu_source,mu_selected_m3_s2,"
           "a_observed_au,a_sigma_au,p_observed_days,p_sigma_days,"
           "st_mass_msun,st_mass_sigma_msun,pl_bmasse_mearth,"
           "pl_bmasse_sigma_mearth,mu_mu1_m3_s2,mu_mu2_m3_s2,"
           "mu_abs_diff_m3_s2,mu_rel_diff,mu_threshold,mu_mismatch_flagged,"
           "obs_incl_deg,obs_eccen,tperi_bjd,tperi_sigma_bjd,"
           "st_mass_reflink,pl_orbsmax_reflink,pl_orbper_reflink,"
           "pl_bmasse_reflink,pl_orbincl_reflink,"
           "sy_snum,sy_pnum,discoverymethod,disc_year,"
           "observed_a_observed_p,flags,derived_notes\n";

    std::size_t mu1_count = 0;
    std::size_t mu2_count = 0;
    std::size_t mismatch = 0;
    std::size_t low_quality_tperi = 0;
    std::size_t completed = 0;
    std::size_t uncompleted = 0;
    std::size_t blocked = 0;
    for (const generation::OrbitDraft& draft : drafts) {
        switch (draft.state) {
        case generation::DraftState::Completed: ++completed; break;
        case generation::DraftState::Uncompleted: ++uncompleted; break;
        case generation::DraftState::Blocked: ++blocked; break;
        }
        const auto host_it = host_by_name.find(draft.system);
        const generation::HostInputs* host =
            host_it != host_by_name.end() ? host_it->second : nullptr;
        const generation::PlanetInputs* planet = nullptr;
        if (host != nullptr) {
            for (const generation::PlanetInputs& candidate : host->planets) {
                if (candidate.pl_name == draft.planet) {
                    planet = &candidate;
                    break;
                }
            }
        }

        // Independent recomputation of both mu candidates (the inventory must
        // not depend on the implementation's internal flag alone):
        const bool a_obs = planet != nullptr &&
                           planet->pl_orbsmax.state ==
                               generation::ValueState::Observed &&
                           planet->pl_orbsmax.value &&
                           *planet->pl_orbsmax.value > 0.0;
        const bool p_obs = planet != nullptr &&
                           planet->pl_orbper.state ==
                               generation::ValueState::Observed &&
                           planet->pl_orbper.value &&
                           *planet->pl_orbper.value > 0.0;
        const bool st_obs = host != nullptr &&
                            host->st_mass.state ==
                                generation::ValueState::Observed &&
                            host->st_mass.value && *host->st_mass.value > 0.0;
        const bool pl_obs = planet != nullptr &&
                            planet->pl_bmasse.state ==
                                generation::ValueState::Observed &&
                            planet->pl_bmasse.value;
        double mu1 = 0.0;
        bool have_mu1 = false;
        if (a_obs && p_obs) {
            mu1 = generation::mu_from_relative_orbit(
                *planet->pl_orbsmax.value * constants.astronomical_unit_m,
                *planet->pl_orbper.value * generation::kSecondsPerDay);
            have_mu1 = true;
            ++mu1_count;
        }
        double mu2 = 0.0;
        bool have_mu2 = false;
        if (st_obs) {
            const double host_kg = *host->st_mass.value *
                                   constants.units.solar_mass_kg;
            const double planet_kg =
                pl_obs ? *planet->pl_bmasse.value *
                             constants.units.earth_mass_kg
                       : 0.0;
            mu2 = generation::mu_from_parent_mass(
                constants.gravitational_constant_m3_kg1_s2, host_kg,
                planet_kg);
            have_mu2 = true;
            if (draft.mu_source == "derived_from_parent_mass") {
                ++mu2_count;
            }
        }
        const bool crosscheck_possible = have_mu1 && have_mu2;
        const double abs_diff = crosscheck_possible ? std::abs(mu1 - mu2) : 0.0;
        const double rel_diff =
            crosscheck_possible && mu2 > 0.0 ? abs_diff / mu2 : 0.0;
        const bool flagged = crosscheck_possible &&
                             rel_diff > config.mu_crosscheck_relative_tolerance;
        if (flagged) {
            ++mismatch;
        }

        std::string flags_joined;
        for (const std::string& flag : draft.flags) {
            if (!flags_joined.empty()) {
                flags_joined += " | ";
            }
            flags_joined += flag;
            if (flag.rfind("mu_crosscheck_mismatch", 0) == 0) {
                // counted via mismatch above
            }
            if (flag.rfind("low_quality_tperi", 0) == 0) {
                ++low_quality_tperi;
            }
        }
        std::string notes_joined;
        for (const std::string& note : draft.derived_value_notes) {
            if (!notes_joined.empty()) {
                notes_joined += " | ";
            }
            notes_joined += note;
        }

        const generation::ObservedValue* incl =
            planet ? &planet->pl_orbincl : nullptr;
        const generation::ObservedValue* ecc =
            planet ? &planet->pl_orbeccen : nullptr;
        const generation::ObservedValue* tper =
            planet ? &planet->pl_orbtper : nullptr;

        out << csv_field(draft.system) << ',' << csv_field(draft.planet)
            << ',' << generation::to_string(draft.state) << ','
            << csv_field(draft.mu_source) << ','
            << std::format("{:.17e}", draft.mu_m3_s2) << ','
            << (a_obs ? fmt_opt(planet->pl_orbsmax.value) : std::string{})
            << ',' << fmt_opt(planet ? planet->pl_orbsmax.uncertainty
                                     : std::nullopt)
            << ',' << (p_obs ? fmt_opt(planet->pl_orbper.value) : std::string{})
            << ',' << fmt_opt(planet ? planet->pl_orbper.uncertainty
                                     : std::nullopt)
            << ',' << (st_obs ? fmt_opt(host->st_mass.value) : std::string{})
            << ',' << fmt_opt(host ? host->st_mass.uncertainty : std::nullopt)
            << ',' << (pl_obs ? fmt_opt(planet->pl_bmasse.value)
                              : std::string{})
            << ',' << fmt_opt(planet ? planet->pl_bmasse.uncertainty
                                     : std::nullopt)
            << ',' << (have_mu1 ? std::format("{:.17e}", mu1) : std::string{})
            << ',' << (have_mu2 ? std::format("{:.17e}", mu2) : std::string{})
            << ',' << (crosscheck_possible
                           ? std::format("{:.17e}", abs_diff)
                           : std::string{})
            << ',' << (crosscheck_possible ? std::format("{:.17e}", rel_diff)
                                           : std::string{})
            << ',' << std::format("{}", config.mu_crosscheck_relative_tolerance)
            << ',' << (flagged ? "yes" : "no") << ','
            << (incl && incl->state == generation::ValueState::Observed
                    ? fmt_opt(incl->value)
                    : std::string{})
            << ',' << (ecc && ecc->state == generation::ValueState::Observed
                           ? fmt_opt(ecc->value)
                           : std::string{})
            << ',' << (tper && tper->state == generation::ValueState::Observed
                           ? fmt_opt(tper->value)
                           : std::string{})
            << ',' << fmt_opt(tper ? tper->uncertainty : std::nullopt) << ','
            << csv_field(raw(draft.planet, "st_mass_reflink")) << ','
            << csv_field(raw(draft.planet, "pl_orbsmax_reflink")) << ','
            << csv_field(raw(draft.planet, "pl_orbper_reflink")) << ','
            << csv_field(raw(draft.planet, "pl_bmasse_reflink")) << ','
            << csv_field(raw(draft.planet, "pl_orbincl_reflink")) << ','
            << csv_field(raw(draft.planet, "sy_snum")) << ','
            << csv_field(raw(draft.planet, "sy_pnum")) << ','
            << csv_field(raw(draft.planet, "discoverymethod")) << ','
            << csv_field(raw(draft.planet, "disc_year")) << ','
            << ((a_obs && p_obs) ? "yes" : "no") << ','
            << csv_field(flags_joined) << ',' << csv_field(notes_joined)
            << '\n';
    }

    // Excluded hosts (no drafts) — recorded for the inventory summary.
    for (const generation::EligibilityRecord& record : eligibility.decisions) {
        if (record.decision == generation::EligibilityDecision::Excluded) {
            out << "EXCLUDED," << csv_field(record.hostname) << ",,"
                << csv_field(record.reason_code) << ",,,,,,,,,,,,,,,,,,,,,,,,"
                << ",,,," << csv_field(record.reason_detail) << "\n";
        }
    }

    std::cerr << "drafts=" << drafts.size() << " completed=" << completed
              << " uncompleted=" << uncompleted << " blocked=" << blocked
              << " mu1_applicable=" << mu1_count
              << " mu2_selected=" << mu2_count
              << " crosscheck_possible=" << mu1_count
              << " mu_mismatch_flagged=" << mismatch
              << " low_quality_tperi=" << low_quality_tperi << '\n';
    return 0;
}