#pragma once

// K1007-013: versioned moon-population configuration (pure, no I/O).
//
// Same conventions as generation/config.hpp (K1007-007): every
// output-affecting knob lives here; `config_identity()` is the sha256 of a
// canonical text rendering, so any change is a different run by construction
// (moon-generation-policy.md §3/§4). Physical constants are NOT here: they
// are injected via MoonConstants from the seeded game_constants table
// (K1007-006/007 pattern: the pure core never hardcodes them).

#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

#include "catalog/sha256.hpp"
#include "generation/rng.hpp"

namespace kepler::moons {

// One population band of the count policy (moon-generation-policy.md §3.1).
// `max_moons` is the hard cap for the class (≤ 20, assignment limit);
// `probabilities` is the drawn-count distribution indexed by count (index 0
// = zero moons). Frequencies must sum to 1 within tolerance; any zero
// probability is legal.
struct PopulationBand {
    std::string name;             // 'rocky'|'super_earth'|'neptunian'|'giant'
    double min_mass_earth{0.0};   // inclusive lower bound in Earth masses
    double max_mass_earth{0.0};   // exclusive upper bound (0 = unbounded)
    std::size_t max_moons{0};
    std::vector<double> probabilities;
};

struct MoonConfig {
    // Run-triple identity (moon-generation-policy.md §3).
    std::string generator_key{"moon-populate"};
    std::string algorithm_version{"0.1.0"};
    std::string policy_version{"k1007-moons-v1"};

    // Fixed documented seed constant (ASCII "K1007"); changing it is a new
    // run identity by construction.
    std::uint64_t seed{0x4B31303037ULL};

    // Stability geometry (policy §3.2).
    double hill_outer_fraction{0.35};   // r_out = f_out * r_H
    double roche_clearance_factor{1.25}; // periapsis >= f_roche * d_Roche
    double roche_fluid_coefficient{2.456}; // d = 2.456 R_p (rho_p/rho_m)^(1/3)
    double sibling_spacing_factor{1.35};   // geometric a-ladder factor
    double max_eccentricity{0.06};
    double max_inclination_deg{5.0};
    double outer_anchor_margin_min{1.05}; // a_outermost = r_out / u, u in [min, max]
    double outer_anchor_margin_max{1.25};

    // Moon mass-ratio bands (policy §3.3).
    double regular_q_fraction{0.95};   // probability of the regular band
    double regular_q_min{1.0e-8};      // log-uniform lower bound
    double regular_q_max{3.0e-4};      // log-uniform upper bound
    double large_q_min{3.0e-4};        // large-satellite exception band
    double large_q_max{1.5e-2};        // (Earth's Moon q ~ 1.23e-2 anchor)

    // Assumed densities (policy §3.3) and the missing-parent-radius tier
    // (policy §3.4). kg/m^3.
    double rocky_moon_density{3000.0};
    double icy_moon_density{1800.0};
    double rocky_planet_assumed_density{5500.0};
    double giant_planet_assumed_density{1300.0};
    // Mass (Earth masses) at/above which a planet counts as "giant" for the
    // assumed-density and moon-density tiers (policy §3.3/§3.4).
    double giant_density_threshold_earth{100.0};
    // Mass (Earth masses) at/above which moons of a planet are drawn from
    // the icy-density tier (policy §3.3; default = neptunian band floor,
    // Galilean/Saturnian regular-satellite range).
    double icy_moon_threshold_earth{20.0};

    // Bounded deterministic retry budget for failing moon candidates
    // (policy §5): additional draws per moon before dropping it.
    std::size_t max_candidate_retries{3};

    // Population bands, ordered by increasing mass class. The generator
    // classifies each planet by mass into the first band whose
    // [min, max) window contains it (max_mass_earth == 0 means unbounded).
    std::vector<PopulationBand> bands{
        PopulationBand{"rocky", 0.0, 2.0, 2, {0.70, 0.20, 0.10}},
        PopulationBand{"super_earth", 2.0, 20.0, 3,
                       {0.30, 0.30, 0.20, 0.20}},
        PopulationBand{"neptunian", 20.0, 100.0, 8,
                       {0.05, 0.15, 0.25, 0.25, 0.15, 0.08, 0.04, 0.03}},
        PopulationBand{"giant", 100.0, 0.0, 20,
                       {0.02, 0.03, 0.05, 0.08, 0.10, 0.12, 0.12, 0.10,
                        0.09, 0.07, 0.055, 0.05, 0.04, 0.03, 0.02, 0.01,
                        0.005, 0.005, 0.0025, 0.0025}},
    };

    // Fail-closed validation of the whole config (deterministic first
    // violation).
    bool validate(std::string& error_out) const {
        if (generator_key.empty() || algorithm_version.empty() ||
            policy_version.empty()) {
            error_out = "empty generator key/version/policy identity";
            return false;
        }
        const auto finite = [](double v) { return std::isfinite(v); };
        if (!finite(hill_outer_fraction) || hill_outer_fraction <= 0.0 ||
            hill_outer_fraction > 0.5) {
            error_out = "hill_outer_fraction must be in (0, 0.5]";
            return false;
        }
        if (!finite(roche_clearance_factor) || roche_clearance_factor < 1.0) {
            error_out = "roche_clearance_factor must be >= 1";
            return false;
        }
        if (!finite(roche_fluid_coefficient) ||
            roche_fluid_coefficient <= 0.0) {
            error_out = "roche_fluid_coefficient must be > 0";
            return false;
        }
        if (!finite(sibling_spacing_factor) || sibling_spacing_factor <= 1.0) {
            error_out = "sibling_spacing_factor must be > 1";
            return false;
        }
        if (!finite(max_eccentricity) || max_eccentricity < 0.0 ||
            max_eccentricity >= 1.0) {
            error_out = "max_eccentricity must be in [0, 1)";
            return false;
        }
        // Non-crossing guarantee for the geometric ladder: the spacing
        // factor must dominate the worst-case (1+e)/(1-e) aperture.
        if (sibling_spacing_factor < (1.0 + max_eccentricity) /
                                         (1.0 - max_eccentricity)) {
            error_out =
                "sibling_spacing_factor must be >= (1+e)/(1-e) for the "
                "non-crossing guarantee";
            return false;
        }
        if (!finite(max_inclination_deg) || max_inclination_deg < 0.0 ||
            max_inclination_deg > 180.0) {
            error_out = "max_inclination_deg must be in [0, 180]";
            return false;
        }
        if (!finite(outer_anchor_margin_min) ||
            !finite(outer_anchor_margin_max) ||
            outer_anchor_margin_min < 1.0 ||
            outer_anchor_margin_min > outer_anchor_margin_max) {
            error_out =
                "outer anchor margins must satisfy 1 <= min <= max";
            return false;
        }
        if (!finite(regular_q_fraction) || regular_q_fraction < 0.0 ||
            regular_q_fraction > 1.0) {
            error_out = "regular_q_fraction must be in [0, 1]";
            return false;
        }
        for (const double q : {regular_q_min, regular_q_max, large_q_min,
                               large_q_max}) {
            if (!finite(q) || !(q > 0.0) || q >= 1.0) {
                error_out = "mass-ratio bounds must be finite in (0, 1)";
                return false;
            }
        }
        if (!(regular_q_min < regular_q_max) ||
            !(large_q_min < large_q_max) ||
            !(regular_q_max <= large_q_min)) {
            error_out = "mass-ratio bands must satisfy "
                        "0 < reg_min < reg_max <= large_min < large_max < 1";
            return false;
        }
        for (const double density : {rocky_moon_density, icy_moon_density,
                                     rocky_planet_assumed_density,
                                     giant_planet_assumed_density}) {
            if (!finite(density) || !(density > 0.0)) {
                error_out = "densities must be finite and > 0";
                return false;
            }
        }
        if (!finite(giant_density_threshold_earth) ||
            !(giant_density_threshold_earth > 0.0)) {
            error_out = "giant density threshold must be > 0";
            return false;
        }
        if (!finite(icy_moon_threshold_earth) ||
            !(icy_moon_threshold_earth > 0.0)) {
            error_out = "icy moon threshold must be > 0";
            return false;
        }
        if (bands.empty()) {
            error_out = "population policy needs at least one band";
            return false;
        }
        double previous_max = 0.0;
        for (const PopulationBand& band : bands) {
            if (band.name.empty()) {
                error_out = "population band with empty name";
                return false;
            }
            if (!finite(band.min_mass_earth) ||
                !(band.min_mass_earth >= 0.0) ||
                band.min_mass_earth < previous_max) {
                error_out = "band '" + band.name +
                            "' windows must be ordered and non-overlapping";
                return false;
            }
            previous_max = band.min_mass_earth;
            if (band.max_mass_earth != 0.0) {
                if (!finite(band.max_mass_earth) ||
                    !(band.max_mass_earth > band.min_mass_earth)) {
                    error_out = "band '" + band.name +
                                "' needs max > min (0 = unbounded)";
                    return false;
                }
                previous_max = band.max_mass_earth;
            }
            if (band.max_moons == 0 || band.max_moons > 20) {
                error_out = "band '" + band.name +
                            "' max_moons must be in [1, 20] (assignment limit)";
                return false;
            }
            if (band.probabilities.empty() ||
                band.probabilities.size() > band.max_moons + 1) {
                error_out = "band '" + band.name +
                            "' probability count must be in [1, max_moons+1]";
                return false;
            }
            double total = 0.0;
            for (std::size_t k = 0; k < band.probabilities.size(); ++k) {
                const double p = band.probabilities[k];
                if (!finite(p) || p < 0.0 || p > 1.0) {
                    error_out = "band '" + band.name + "' probability " +
                                std::to_string(k) + " must be in [0, 1]";
                    return false;
                }
                total += p;
            }
            if (std::fabs(total - 1.0) > 1.0e-9) {
                error_out = "band '" + band.name +
                            "' probabilities must sum to 1 (within 1e-9)";
                return false;
            }
        }
        error_out.clear();
        return true;
    }

    // Deterministic config identity: sha256 of the canonical text below
    // (fixed field order, shortest-round-trip doubles — locale-independent).
    std::string config_identity() const {
        std::string text;
        text += std::format("generator_key={}\n", generator_key);
        text += std::format("algorithm_version={}\n", algorithm_version);
        text += std::format("policy_version={}\n", policy_version);
        text += std::format("seed={}\n", seed);
        text += std::format("hill_outer_fraction={}\n", hill_outer_fraction);
        text += std::format("roche_clearance_factor={}\n",
                            roche_clearance_factor);
        text += std::format("roche_fluid_coefficient={}\n",
                            roche_fluid_coefficient);
        text += std::format("sibling_spacing_factor={}\n",
                            sibling_spacing_factor);
        text += std::format("max_eccentricity={}\n", max_eccentricity);
        text += std::format("max_inclination_deg={}\n", max_inclination_deg);
        text += std::format("outer_anchor_margin_min={}\n",
                            outer_anchor_margin_min);
        text += std::format("outer_anchor_margin_max={}\n",
                            outer_anchor_margin_max);
        text += std::format("regular_q_fraction={}\n", regular_q_fraction);
        text += std::format("regular_q_min={}\n", regular_q_min);
        text += std::format("regular_q_max={}\n", regular_q_max);
        text += std::format("large_q_min={}\n", large_q_min);
        text += std::format("large_q_max={}\n", large_q_max);
        text += std::format("rocky_moon_density={}\n", rocky_moon_density);
        text += std::format("icy_moon_density={}\n", icy_moon_density);
        text += std::format("rocky_planet_assumed_density={}\n",
                            rocky_planet_assumed_density);
        text += std::format("giant_planet_assumed_density={}\n",
                            giant_planet_assumed_density);
        text += std::format("giant_density_threshold_earth={}\n",
                            giant_density_threshold_earth);
        text += std::format("icy_moon_threshold_earth={}\n",
                            icy_moon_threshold_earth);
        text += std::format("max_candidate_retries={}\n", max_candidate_retries);
        for (const PopulationBand& band : bands) {
            text += std::format("band|{}|{}|{}|{}\n", band.name,
                                band.min_mass_earth, band.max_mass_earth,
                                band.max_moons);
            for (const double p : band.probabilities) {
                text += std::format("  prob|{}\n", p);
            }
        }
        return catalog::Sha256::hex_of(text);
    }
};

// Physical constants injected into the pure core (seeded game_constants;
// the core never hardcodes them).
struct MoonConstants {
    double gravitational_constant_m3_kg1_s2{0}; // seeded: 6.67430e-11
    double earth_mass_kg{0};                    // seeded: 5.9722e24
};

} // namespace kepler::moons