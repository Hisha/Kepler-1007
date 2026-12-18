#pragma once

// K1007-007: versioned generation configuration (pure, no I/O).
//
// Every output-affecting knob of the catalog eligibility + orbital
// completion core lives here (K1007-006 generation-rules §5.2 heuristic
// register: all are config-tunable design knobs). The config is versioned:
// `config_identity()` is the sha256 of a canonical text rendering, so any
// change is a different run by construction (architecture-proposal §3.1/§3.4).
//
// Physical constants are NOT here: they are injected via GenerationConstants
// (generation-rules §1: read from game_constants, never hardcoded in the
// pure core). This header only carries policy.

#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

#include "catalog/normalize.hpp"
#include "catalog/sha256.hpp"

namespace kepler::generation {

// One inclination band of the system-plane generation policy
// (reference-frame-and-provenance §2.3; R02/R05). Frequencies are design
// knobs — zero in any band is valid; the total must be > 0. The drawn
// inclination is uniform over [min_deg, max_deg) degrees.
struct InclinationBand {
    std::string name;
    double frequency{0};
    double min_deg{0};
    double max_deg{0};
};

// The configurable inclination-band policy (R-CMP-I1 / R-PLN-05).
struct InclinationBandPolicy {
    // Default (config v1, owner-approved R02/R05): ~90% near-coplanar,
    // remainder spread over moderate / polar / retrograde bands. Bands are
    // game-design choices, not occurrence rates. The retrograde band is
    // [90, 180) — i = 180 exactly is a measure-zero endpoint and is never
    // drawn (the `orbits` CHECK allows it for observed values only).
    std::vector<InclinationBand> bands{
        InclinationBand{"near_coplanar", 0.90, 0.0, 5.0},
        InclinationBand{"moderate", 0.06, 5.0, 40.0},
        InclinationBand{"polar", 0.02, 85.0, 95.0},
        InclinationBand{"retrograde", 0.02, 90.0, 180.0},
    };
};

struct GenerationConfig {
    // Run-triple identity (architecture-proposal §3.4): the generator key
    // is fixed by the design; the algorithm version is bumped by any
    // output-affecting behavior change.
    std::string generator_key{"universe-populate"};
    std::string algorithm_version{"0.1.0"};

    // Eligibility policy version (R-ELIG-01 semantics; recorded on every
    // decision, schema-review §6.4 shape).
    std::string eligibility_policy_version{"k1007-elig-v1"};

    // Epoch anchor E0 (R-CMP-EP1 / reference-frame §3.1): game time zero
    // <=> t_BJD = E0. Default 2450000.0 BJD (owner-tunable, OQ-4).
    double epoch_anchor_bjd{2450000.0};

    // Canonical circular-orbit convention (R01 / reference-frame §2.4):
    // omega = 0 when eccentricity is the generated e=0 assumption.
    double canonical_omega_deg{0.0};

    // Host-mass plausibility window for R-ELIG-01 (conservative bounds
    // spanning substellar -> early supergiant masses; a documented
    // conservative rule, not a magic number).
    double min_plausible_host_mass_solar{0.008};
    double max_plausible_host_mass_solar{300.0};

    // MU1 cross-check: relative mismatch beyond this tolerance between
    // 4*pi^2*a^3/P^2 and G*(M_star + M_pl) is FLAGGED, never corrected
    // (R-CMP-MU1; preservation outranks consistency).
    double mu_crosscheck_relative_tolerance{0.10};

    // Low-quality Tperi anchor: uncertainty exceeding this fraction of P
    // is flagged in the run record (R-CMP-M0-1 / reference-frame §3.3).
    double tperi_low_quality_fraction{0.5};

    InclinationBandPolicy inclination;

    // Fail-closed validation of the whole config. Returns false with a
    // deterministic reason on the first violation.
    bool validate(std::string& error_out) const {
        if (generator_key.empty() || algorithm_version.empty() ||
            eligibility_policy_version.empty()) {
            error_out = "empty generator key/version/policy identity";
            return false;
        }
        if (!std::isfinite(epoch_anchor_bjd)) {
            error_out = "epoch_anchor_bjd must be finite";
            return false;
        }
        if (!std::isfinite(canonical_omega_deg)) {
            error_out = "canonical_omega_deg must be finite";
            return false;
        }
        if (!std::isfinite(min_plausible_host_mass_solar) ||
            !std::isfinite(max_plausible_host_mass_solar) ||
            min_plausible_host_mass_solar <= 0.0 ||
            min_plausible_host_mass_solar > max_plausible_host_mass_solar) {
            error_out = "host-mass plausibility window must satisfy "
                        "0 < min <= max";
            return false;
        }
        if (!std::isfinite(mu_crosscheck_relative_tolerance) ||
            mu_crosscheck_relative_tolerance < 0.0) {
            error_out = "mu cross-check tolerance must be finite and >= 0";
            return false;
        }
        if (!std::isfinite(tperi_low_quality_fraction) ||
            tperi_low_quality_fraction <= 0.0) {
            error_out = "Tperi low-quality fraction must be finite and > 0";
            return false;
        }
        if (inclination.bands.empty()) {
            error_out = "inclination policy needs at least one band";
            return false;
        }
        double total = 0.0;
        for (const InclinationBand& band : inclination.bands) {
            if (band.name.empty()) {
                error_out = "inclination band with empty name";
                return false;
            }
            if (!std::isfinite(band.frequency) || band.frequency < 0.0 ||
                band.frequency > 1.0) {
                error_out = "band '" + band.name +
                            "' frequency must be in [0, 1]";
                return false;
            }
            if (!std::isfinite(band.min_deg) || !std::isfinite(band.max_deg) ||
                band.min_deg < 0.0 || band.max_deg > 180.0 ||
                band.min_deg >= band.max_deg) {
                error_out = "band '" + band.name +
                            "' needs 0 <= min < max <= 180";
                return false;
            }
            total += band.frequency;
        }
        if (!(total > 0.0)) {
            error_out = "inclination band frequencies must sum to > 0";
            return false;
        }
        error_out.clear();
        return true;
    }

    // Deterministic config identity: sha256 of the canonical text below
    // (fixed field order, shortest-round-trip doubles — locale-independent
    // and std::format-stable on one platform/toolchain).
    std::string config_identity() const {
        std::string text;
        text += std::format("generator_key={}\n", generator_key);
        text += std::format("algorithm_version={}\n", algorithm_version);
        text +=
            std::format("eligibility_policy_version={}\n", eligibility_policy_version);
        text += std::format("epoch_anchor_bjd={}\n", epoch_anchor_bjd);
        text += std::format("canonical_omega_deg={}\n", canonical_omega_deg);
        text += std::format("min_plausible_host_mass_solar={}\n",
                            min_plausible_host_mass_solar);
        text += std::format("max_plausible_host_mass_solar={}\n",
                            max_plausible_host_mass_solar);
        text += std::format("mu_crosscheck_relative_tolerance={}\n",
                            mu_crosscheck_relative_tolerance);
        text += std::format("tperi_low_quality_fraction={}\n",
                            tperi_low_quality_fraction);
        for (const InclinationBand& band : inclination.bands) {
            text += std::format("band|{}|{}|{}|{}\n", band.name, band.frequency,
                                band.min_deg, band.max_deg);
        }
        return catalog::Sha256::hex_of(text);
    }
};

// Physical constants injected into the completion core (generation-rules
// §1: values come from the seeded game_constants table; the pure core never
// hardcodes them). `units` reuses the K1007-004 conversion factors.
struct GenerationConstants {
    double gravitational_constant_m3_kg1_s2{0}; // seeded: 6.67430e-11
    double astronomical_unit_m{0};              // seeded: 1.495978707e11
    catalog::UnitConstants units;               // seeded mass/radius factors
};

} // namespace kepler::generation