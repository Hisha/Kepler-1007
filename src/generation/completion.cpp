// K1007-007: observed-orbit completion implementation. See completion.hpp
// for the contract. Pure: no I/O, no DB, no clock, no global RNG, no
// locale-sensitive formatting, no unordered-container iteration in output
// order (REQ-007-006).

#include "generation/completion.hpp"

#include <format>
#include <map>

#include "db/orbit_rules.hpp"
#include "generation/orbital_math.hpp"
#include "generation/rng.hpp"

namespace kepler::generation {

std::string_view to_string(ProvenanceClass value) {
    switch (value) {
    case ProvenanceClass::Observed:
        return "observed";
    case ProvenanceClass::Derived:
        return "derived";
    case ProvenanceClass::Estimated:
        return "estimated";
    case ProvenanceClass::Generated:
        return "generated";
    }
    return "unknown";
}

std::string_view to_string(ReferenceFrame value) {
    switch (value) {
    case ReferenceFrame::NotApplicable:
        return "n/a";
    case ReferenceFrame::Sky:
        return "sky";
    case ReferenceFrame::SystemPlane:
        return "system_plane";
    case ReferenceFrame::UnspecifiedCompletion:
        return "unspecified-completion";
    }
    return "unknown";
}

std::string_view to_string(DraftState value) {
    switch (value) {
    case DraftState::Completed:
        return "completed";
    case DraftState::Uncompleted:
        return "uncompleted";
    case DraftState::Blocked:
        return "blocked";
    }
    return "unknown";
}

namespace {

// The domain-separation prefix of the subseed derivation
// (architecture-proposal §3.2).
constexpr std::string_view kDomainPrefix = "k1007-gen-v1";

// Expected unit literals of the catalog properties consumed by completion
// (K1007-004 normalize.cpp emits exactly these; a mismatch is a flagged
// rejection, never a silent reinterpretation — REQ-007-007).
constexpr std::optional<std::string> kUnitDay{"day"};
constexpr std::optional<std::string> kUnitAu{"AU"};
constexpr std::optional<std::string> kUnitNone{std::nullopt};
constexpr std::optional<std::string> kUnitBjd{"BJD"};
constexpr std::optional<std::string> kUnitDeg{"deg"};
constexpr std::optional<std::string> kUnitEarthMass{"earth_mass"};

// One unit check entry: property value + its expected unit literal.
struct UnitCheck {
    std::string_view property;
    const ObservedValue* value;
    const std::optional<std::string>* expected;
};

// Only observed values are unit-checked (missing/malformed carry their own
// states; a mismatch never reinterprets a value).
bool unit_matches(const ObservedValue& value,
                  const std::optional<std::string>& expected) {
    if (value.state != ValueState::Observed) {
        return true;
    }
    return value.unit == expected;
}

// R-CMP-REC dominant observation: first present in the fixed order
// [pl_orbsmax, pl_orbper, pl_orbtper, pl_orbeccen, pl_orbincl].
std::string dominant_observation_key(const PlanetInputs& planet) {
    const ObservedValue* candidates[] = {
        &planet.pl_orbsmax, &planet.pl_orbper, &planet.pl_orbtper,
        &planet.pl_orbeccen, &planet.pl_orbincl,
    };
    for (const ObservedValue* candidate : candidates) {
        if (candidate->state == ValueState::Observed) {
            return candidate->source_observation_key;
        }
    }
    return {};
}

// Selects the inclination band for a seeded unit draw (frequencies are
// config knobs; zero in a band is valid; the total is > 0 by config
// validation). Deterministic: fixed band order, cumulative comparison.
const InclinationBand& select_band(const InclinationBandPolicy& policy,
                                   double u) {
    double total = 0.0;
    for (const InclinationBand& band : policy.bands) {
        total += band.frequency;
    }
    const double target = u * total;
    double cumulative = 0.0;
    for (const InclinationBand& band : policy.bands) {
        cumulative += band.frequency;
        if (target < cumulative) {
            return band;
        }
    }
    return policy.bands.back();
}

ElementProvenance make_provenance(
    std::string_view element_key, ProvenanceClass provenance_class,
    std::optional<std::string> source_observation_key,
    std::optional<std::string> formula_id, ReferenceFrame reference_frame,
    std::optional<std::string> assumption_note,
    std::optional<double> uncertainty,
    std::optional<std::string> uncertainty_kind) {
    ElementProvenance provenance;
    provenance.element_key = element_key;
    provenance.provenance_class = provenance_class;
    provenance.source_observation_key = std::move(source_observation_key);
    provenance.formula_id = std::move(formula_id);
    provenance.reference_frame = reference_frame;
    provenance.assumption_note = std::move(assumption_note);
    provenance.uncertainty = uncertainty;
    provenance.uncertainty_kind = std::move(uncertainty_kind);
    return provenance;
}

} // namespace

std::vector<OrbitDraft> complete_observed_orbits(
    const GenerationInputs& inputs, const EligibilityResult& eligibility,
    const GenerationConfig& config, const GenerationConstants& constants,
    std::uint64_t seed) {
    std::vector<OrbitDraft> drafts;

    // Canonical host lookup: hostname -> inputs (std::map is used for
    // lookups only; output ordering comes from the canonical
    // eligibility.eligible_hostnames list, never from container iteration).
    std::map<std::string, const HostInputs*> host_index;
    for (const HostInputs& host : inputs.hosts) {
        host_index.emplace(host.hostname, &host);
    }

    // Completes one planet (early returns encode every fail-closed path;
    // no goto across initializations — the seeded stream is constructed
    // only on the paths that draw).
    const auto process_planet =
        [&](const HostInputs& host, const PlanetInputs& planet,
            std::uint64_t body_subseed) -> OrbitDraft {
        OrbitDraft draft;
        draft.planet = planet.pl_name;
        draft.system = host.hostname;
        draft.epoch_game_us = 0; // R-CMP-EP1 (set even on failure paths)
        draft.run_context = std::format(
            "algorithm_version={} config_identity={} seed={} "
            "system_subseed={} body_subseed={}",
            config.algorithm_version, config.config_identity(), seed,
            derive_system_subseed(seed, kDomainPrefix,
                                  config.generator_key,
                                  config.algorithm_version, host.hostname),
            body_subseed);

        // ── Unit contract: observed values must carry their expected unit
        // literal (fail closed; never reinterpret). ────────────────────────
        const std::optional<std::string> none_unit = std::nullopt;
        const UnitCheck unit_checks[] = {
            {"pl_orbper", &planet.pl_orbper, &kUnitDay},
            {"pl_orbsmax", &planet.pl_orbsmax, &kUnitAu},
            {"pl_orbeccen", &planet.pl_orbeccen, &kUnitNone},
            {"pl_orbtper", &planet.pl_orbtper, &kUnitBjd},
            {"pl_orbincl", &planet.pl_orbincl, &kUnitDeg},
            {"pl_bmasse", &planet.pl_bmasse, &kUnitEarthMass},
        };
        for (const UnitCheck& check : unit_checks) {
            if (!unit_matches(*check.value, *check.expected)) {
                draft.state = DraftState::Blocked;
                draft.reason = std::format(
                    "{}: {} unit '{}' is not '{}'", kReasonUnexpectedUnit,
                    check.property, check.value->unit.value_or("<none>"),
                    check.expected->value_or("<none>"));
                return draft;
            }
        }

        // ── Masses (kg). Planet mass is the reported M*sin i as published
        // — never inflated (R-CMP-MU2). ────────────────────────────────────
        double host_mass_kg = 0.0;
        const bool host_mass_ok =
            host.st_mass.state == ValueState::Observed &&
            host.st_mass.value && std::isfinite(*host.st_mass.value) &&
            *host.st_mass.value > 0.0;
        if (host_mass_ok) {
            host_mass_kg = *host.st_mass.value * constants.units.solar_mass_kg;
        }
        double planet_mass_kg = 0.0;
        const bool planet_mass_observed =
            planet.pl_bmasse.state == ValueState::Observed &&
            planet.pl_bmasse.value && std::isfinite(*planet.pl_bmasse.value);
        if (planet_mass_observed) {
            planet_mass_kg =
                *planet.pl_bmasse.value * constants.units.earth_mass_kg;
        }

        // ── Scale elements (R-CMP-A1/A2/A3, P1/P3). ───────────────────────
        const bool a_observed =
            planet.pl_orbsmax.state == ValueState::Observed &&
            planet.pl_orbsmax.value && std::isfinite(*planet.pl_orbsmax.value);
        const bool p_observed =
            planet.pl_orbper.state == ValueState::Observed &&
            planet.pl_orbper.value && std::isfinite(*planet.pl_orbper.value) &&
            *planet.pl_orbper.value > 0.0;

        if (!a_observed && !p_observed) {
            // R-CMP-A3/P3: fail closed — no fabricated scale, no mu, no
            // phase. (Unreachable on the current snapshot.)
            draft.state = DraftState::Uncompleted;
            draft.reason = std::format(
                "{}: neither pl_orbsmax nor pl_orbper reported",
                kReasonNoScaleElement);
            return draft;
        }

        double semi_major_axis_m = 0.0;
        ElementProvenance a_provenance;
        if (a_observed) {
            // R-CMP-A1: observed, preserved verbatim (AU -> m).
            semi_major_axis_m =
                *planet.pl_orbsmax.value * constants.astronomical_unit_m;
            a_provenance = make_provenance(
                "semi_major_axis_m", ProvenanceClass::Observed,
                planet.pl_orbsmax.source_observation_key, std::nullopt,
                ReferenceFrame::NotApplicable,
                "observed pl_orbsmax preserved verbatim (R-CMP-A1); "
                "uncertainty converted AU -> m",
                planet.pl_orbsmax.uncertainty
                    ? std::optional<double>{
                          *planet.pl_orbsmax.uncertainty *
                          constants.astronomical_unit_m}
                    : std::nullopt,
                planet.pl_orbsmax.uncertainty
                    ? std::optional<std::string>{"sigma_err1"}
                    : std::nullopt);
        }

        double period_days = 0.0;
        if (!p_observed) {
            // R-CMP-P1: P derived from a + mu (host mass). Eligibility
            // guarantees the host mass; re-checked defensively.
            if (!host_mass_ok) {
                draft.state = DraftState::Blocked;
                draft.reason = std::format(
                    "{}: P derivation requires the observed host mass",
                    kReasonHostMassUnavailable);
                return draft;
            }
            const double mu = mu_from_parent_mass(
                constants.gravitational_constant_m3_kg1_s2, host_mass_kg,
                planet_mass_kg);
            const double period_seconds =
                period_seconds_from_semi_major_axis(mu, semi_major_axis_m);
            period_days = period_seconds / kSecondsPerDay;
            draft.derived_value_notes.push_back(std::format(
                "P_days={} formula=R-CMP-P1 mu_m3_s2={} inputs=[{}]",
                period_days, mu, planet.pl_orbsmax.source_observation_key));
        } else {
            period_days = *planet.pl_orbper.value;
        }

        if (!a_observed) {
            // R-CMP-A2: a derived from P + mu (Kepler III).
            if (!host_mass_ok) {
                draft.state = DraftState::Blocked;
                draft.reason = std::format(
                    "{}: a derivation requires the observed host mass",
                    kReasonHostMassUnavailable);
                return draft;
            }
            const double mu = mu_from_parent_mass(
                constants.gravitational_constant_m3_kg1_s2, host_mass_kg,
                planet_mass_kg);
            const double period_seconds = period_days * kSecondsPerDay;
            semi_major_axis_m = semi_major_axis_from_period(mu, period_seconds);
            a_provenance = make_provenance(
                "semi_major_axis_m", ProvenanceClass::Derived,
                planet.pl_orbper.source_observation_key, "R-CMP-A2",
                ReferenceFrame::NotApplicable,
                std::format(
                    "Kepler III from observed P and host mass (R-CMP-A2); "
                    "inputs: {} + {}",
                    planet.pl_orbper.source_observation_key,
                    host.st_mass.source_observation_key),
                std::nullopt, std::nullopt);
        }

        // ── Gravitational parameter (R-CMP-MU1 -> MU2 priority chain). ────
        double mu_m3_s2 = 0.0;
        ElementProvenance mu_provenance;
        if (a_observed && p_observed) {
            // R-CMP-MU1: exact two-body inversion; needs no mass.
            const double period_seconds = period_days * kSecondsPerDay;
            mu_m3_s2 =
                mu_from_relative_orbit(semi_major_axis_m, period_seconds);
            draft.mu_source = "derived_from_relative_orbit";
            mu_provenance = make_provenance(
                "mu_m3_s2", ProvenanceClass::Derived, std::nullopt,
                "R-CMP-MU1", ReferenceFrame::NotApplicable,
                "4*pi^2*a^3/P^2 from the observed relative orbit "
                "(R-CMP-MU1); cross-checked against G*(M_star+M_pl), "
                "mismatch flagged never corrected",
                std::nullopt, std::nullopt);
            // Cross-check (record, never modify): only when the planet mass
            // is reported (M*sin i as published).
            if (planet_mass_observed && host_mass_ok) {
                const double mu_mass_based = mu_from_parent_mass(
                    constants.gravitational_constant_m3_kg1_s2, host_mass_kg,
                    planet_mass_kg);
                const double relative_difference =
                    std::abs(mu_m3_s2 - mu_mass_based) / mu_mass_based;
                if (relative_difference >
                    config.mu_crosscheck_relative_tolerance) {
                    draft.flags.push_back(std::format(
                        "mu_crosscheck_mismatch: relative difference {} "
                        "exceeds tolerance {} (values preserved)",
                        relative_difference,
                        config.mu_crosscheck_relative_tolerance));
                }
            }
        } else {
            // R-CMP-MU2: G * (M_star + M_pl).
            if (!host_mass_ok) {
                draft.state = DraftState::Blocked;
                draft.reason = std::format(
                    "{}: mu requires the observed host mass (no placeholder "
                    "exists)",
                    kReasonHostMassUnavailable);
                return draft;
            }
            mu_m3_s2 = mu_from_parent_mass(
                constants.gravitational_constant_m3_kg1_s2, host_mass_kg,
                planet_mass_kg);
            draft.mu_source = "derived_from_parent_mass";
            mu_provenance = make_provenance(
                "mu_m3_s2", ProvenanceClass::Derived, std::nullopt,
                "R-CMP-MU2", ReferenceFrame::NotApplicable,
                planet_mass_observed
                    ? "G*(M_star + M_pl) with the reported M*sin i as "
                      "published (R-CMP-MU2)"
                    : "G*(M_star) test-particle convention; planet mass not "
                      "reported (R-CMP-MU2; never inflated)",
                std::nullopt, std::nullopt);
        }

        // ── Seeded draws (fixed versioned order: i -> Omega -> omega
        // (unless canonical) -> M0 (unless anchored)). ─────────────────────
        SeededStream stream(body_subseed);

        // Eccentricity (R-CMP-E1/E2).
        double eccentricity = 0.0;
        bool e_is_generated_assumption = false;
        ElementProvenance e_provenance;
        if (planet.pl_orbeccen.state == ValueState::Observed &&
            planet.pl_orbeccen.value) {
            // R-CMP-E2: preserved verbatim — a reported e=0 (e.g.
            // Kepler-1007 b) is an OBSERVATION, provenance-distinct from
            // the generated e=0 assumption (R01, conflict C09).
            eccentricity = *planet.pl_orbeccen.value;
            e_provenance = make_provenance(
                "eccentricity", ProvenanceClass::Observed,
                planet.pl_orbeccen.source_observation_key, std::nullopt,
                ReferenceFrame::NotApplicable,
                "observed pl_orbeccen preserved verbatim (R-CMP-E2); a "
                "reported e=0 is an observation, not the circular assumption",
                planet.pl_orbeccen.uncertainty,
                planet.pl_orbeccen.uncertainty
                    ? std::optional<std::string>{"sigma_err1"}
                    : std::nullopt);
        } else {
            // R-CMP-E1: e = 0 generated assumption + canonical omega=0.
            eccentricity = 0.0;
            e_is_generated_assumption = true;
            e_provenance = make_provenance(
                "eccentricity", ProvenanceClass::Generated, std::nullopt,
                std::nullopt, ReferenceFrame::NotApplicable,
                "circular assumption (R-CMP-E1); canonical omega=0 applies "
                "— distinct from an observed reported e=0",
                std::nullopt, std::nullopt);
        }

        // Inclination (R-CMP-I1/I2; frames kept strictly separate).
        double inclination_deg = 0.0;
        ElementProvenance i_provenance;
        if (planet.pl_orbincl.state == ValueState::Observed &&
            planet.pl_orbincl.value) {
            // R-CMP-I2: sky-frame observable, verbatim — never reinterpreted
            // as a system-plane angle (89.94 deg = near edge-on transit
            // geometry; the reported values > 90 deg are preserved as
            // reported).
            inclination_deg = *planet.pl_orbincl.value;
            i_provenance = make_provenance(
                "inclination_deg", ProvenanceClass::Observed,
                planet.pl_orbincl.source_observation_key, std::nullopt,
                ReferenceFrame::Sky,
                "observed pl_orbincl preserved verbatim in the sky frame "
                "(R-CMP-I2); never reinterpreted as system-plane",
                planet.pl_orbincl.uncertainty,
                planet.pl_orbincl.uncertainty
                    ? std::optional<std::string>{"sigma_err1"}
                    : std::nullopt);
        } else {
            // R-CMP-I1: seeded band draw in the SYSTEM-PLANE frame.
            const InclinationBand& band =
                select_band(config.inclination, stream.uniform_unit());
            inclination_deg = stream.uniform_range(band.min_deg, band.max_deg);
            i_provenance = make_provenance(
                "inclination_deg", ProvenanceClass::Generated, std::nullopt,
                std::nullopt, ReferenceFrame::SystemPlane,
                std::format("seeded band '{}' draw (R-CMP-I1); system-plane "
                            "frame, not an observation",
                            band.name),
                std::nullopt, std::nullopt);
        }

        // Longitude of the ascending node (R-CMP-OM1: ALWAYS generated —
        // the source publishes no node column for any planet).
        const double lon_asc_node_deg = stream.uniform_angle_deg();
        const ElementProvenance omega_provenance = make_provenance(
            "lon_asc_node_deg", ProvenanceClass::Generated, std::nullopt,
            std::nullopt, ReferenceFrame::UnspecifiedCompletion,
            "no node column in the source (0/215); deterministic "
            "uniform[0,360) completion draw (R-CMP-OM1); ascending-node "
            "convention per Murray & Dermott 1999",
            std::nullopt, std::nullopt);

        // Argument of periapsis (R-CMP-W1: always generated; canonical 0
        // when e is the generated e=0 assumption — R01/§2.4).
        double arg_periapsis_deg = 0.0;
        ElementProvenance w_provenance;
        if (e_is_generated_assumption) {
            arg_periapsis_deg = config.canonical_omega_deg;
            w_provenance = make_provenance(
                "arg_periapsis_deg", ProvenanceClass::Generated, std::nullopt,
                std::nullopt, ReferenceFrame::UnspecifiedCompletion,
                "canonical circular convention (R01): omega=0; phase carried "
                "by Omega + M0",
                std::nullopt, std::nullopt);
        } else {
            arg_periapsis_deg = stream.uniform_angle_deg();
            w_provenance = make_provenance(
                "arg_periapsis_deg", ProvenanceClass::Generated, std::nullopt,
                std::nullopt, ReferenceFrame::UnspecifiedCompletion,
                "no argument-of-periapsis column in the source; deterministic "
                "uniform[0,360) completion draw (R-CMP-W1)",
                std::nullopt, std::nullopt);
        }

        // Mean anomaly at epoch (R-CMP-M0-1/M0-2). A period alone never
        // determines absolute phase (R03): only a reported Tperi anchor
        // under the §3.1 convention derives M0.
        double mean_anomaly_at_epoch_deg = 0.0;
        ElementProvenance m0_provenance;
        const bool tperi_usable =
            planet.pl_orbtper.state == ValueState::Observed &&
            planet.pl_orbtper.value && std::isfinite(*planet.pl_orbtper.value);
        if (tperi_usable && period_days > 0.0 && std::isfinite(period_days)) {
            mean_anomaly_at_epoch_deg = mean_anomaly_deg_from_tperi(
                config.epoch_anchor_bjd, *planet.pl_orbtper.value,
                period_days);
            m0_provenance = make_provenance(
                "mean_anomaly_at_epoch_deg", ProvenanceClass::Derived,
                planet.pl_orbtper.source_observation_key, "R-CMP-M0-1",
                ReferenceFrame::NotApplicable,
                std::format(
                    "M0 = 360*frac((E0 - Tperi)/P) under the BJD<->game-time "
                    "convention (R-CMP-M0-1); P source: {}",
                    p_observed ? "observed pl_orbper"
                               : "derived R-CMP-P1"),
                std::nullopt, std::nullopt);
            // Quality caveat (reference-frame §3.3): flag low-quality Tperi
            // anchors; the uncertainty propagates to phase.
            if (planet.pl_orbtper.uncertainty) {
                const double phase_sigma_deg =
                    360.0 * *planet.pl_orbtper.uncertainty / period_days;
                m0_provenance.uncertainty = phase_sigma_deg;
                m0_provenance.uncertainty_kind =
                    "propagated_from_tperi_sigma";
                if (*planet.pl_orbtper.uncertainty >
                    config.tperi_low_quality_fraction * period_days) {
                    draft.flags.push_back(std::format(
                        "low_quality_tperi: uncertainty {} exceeds {} of P "
                        "(flagged; value preserved)",
                        *planet.pl_orbtper.uncertainty,
                        config.tperi_low_quality_fraction));
                }
            }
        } else {
            mean_anomaly_at_epoch_deg = stream.uniform_angle_deg();
            m0_provenance = make_provenance(
                "mean_anomaly_at_epoch_deg", ProvenanceClass::Generated,
                std::nullopt, std::nullopt, ReferenceFrame::NotApplicable,
                "no phase anchor reported; a period alone never determines "
                "absolute phase — deterministic uniform[0,360) draw "
                "(R-CMP-M0-2)",
                std::nullopt, std::nullopt);
        }

        // Epoch (R-CMP-EP1): 0 for every completed row; the declared
        // BJD<->game-time mapping makes the convention explicit.
        const ElementProvenance epoch_provenance = make_provenance(
            "epoch_game_us", ProvenanceClass::Derived, std::nullopt,
            "R-CMP-EP1", ReferenceFrame::NotApplicable,
            std::format(
                "epoch_game_us = (t_BJD - E0)*86400*1e6 with E0={} BJD; game "
                "time zero = the generation epoch (convention, "
                "reference-frame §3.1)",
                config.epoch_anchor_bjd),
            std::nullopt, std::nullopt);

        // ── Assemble; R-STB-04 normalization guard (last resort — any
        // activation is flagged, never silent). ────────────────────────────
        draft.semi_major_axis_m = semi_major_axis_m;
        draft.eccentricity = eccentricity;
        draft.inclination_deg = inclination_deg;
        draft.lon_asc_node_deg = lon_asc_node_deg;
        draft.arg_periapsis_deg = arg_periapsis_deg;
        draft.mean_anomaly_at_epoch_deg = mean_anomaly_at_epoch_deg;
        draft.mu_m3_s2 = mu_m3_s2;

        const std::pair<std::string_view, double*> angle_fields[] = {
            {"lon_asc_node_deg", &draft.lon_asc_node_deg},
            {"arg_periapsis_deg", &draft.arg_periapsis_deg},
            {"mean_anomaly_at_epoch_deg", &draft.mean_anomaly_at_epoch_deg},
        };
        for (const auto& [field, storage] : angle_fields) {
            const double canonical = normalize_angle_deg(*storage);
            if (canonical != *storage) {
                draft.flags.push_back(std::format(
                    "normalization_guard:{} (R-STB-04 activation = bug)",
                    field));
                *storage = canonical;
            }
        }
        // Inclination is NOT wrapped mod 360 (its legal range is [0, 180]);
        // the validator below enforces it.

        draft.dominant_observation_key = dominant_observation_key(planet);

        draft.elements = {
            std::move(a_provenance),   std::move(e_provenance),
            std::move(i_provenance),   std::move(omega_provenance),
            std::move(w_provenance),   std::move(m0_provenance),
            epoch_provenance,          std::move(mu_provenance),
        };

        // ── Final validation with the existing R6 element-range rules
        // (reuse, not reimplementation — REQ-007-007). ─────────────────────
        db::orbit_rules::OrbitView orbit_view;
        orbit_view.semi_major_axis_m = draft.semi_major_axis_m;
        orbit_view.eccentricity = draft.eccentricity;
        orbit_view.inclination_deg = draft.inclination_deg;
        orbit_view.lon_asc_node_deg = draft.lon_asc_node_deg;
        orbit_view.arg_periapsis_deg = draft.arg_periapsis_deg;
        orbit_view.mean_anomaly_at_epoch_deg =
            draft.mean_anomaly_at_epoch_deg;
        orbit_view.epoch_game_us = draft.epoch_game_us;
        orbit_view.mu_m3_s2 = draft.mu_m3_s2;
        std::vector<db::orbit_rules::Violation> violations;
        db::orbit_rules::validate_orbit_elements(orbit_view, violations);
        if (!violations.empty()) {
            draft.state = DraftState::Blocked;
            std::string detail;
            for (const db::orbit_rules::Violation& violation : violations) {
                detail += violation.detail;
                detail += "; ";
            }
            draft.reason =
                std::format("{}: {}", kReasonElementValidation, detail);
        } else {
            draft.state = DraftState::Completed;
        }

        // Provenance shape invariant (fail closed on internal bug).
        for (const ElementProvenance& provenance : draft.elements) {
            if (!provenance.valid_shape()) {
                draft.state = DraftState::Blocked;
                draft.reason = std::format(
                    "{}: provenance shape violation for '{}'",
                    kReasonElementValidation, provenance.element_key);
            }
        }
        return draft;
    };

    for (const std::string& hostname : eligibility.eligible_hostnames) {
        const auto host_it = host_index.find(hostname);
        if (host_it == host_index.end()) {
            continue; // unreachable: eligibility only reports input hosts
        }
        const HostInputs& host = *host_it->second;

        const std::uint64_t system_subseed = derive_system_subseed(
            seed, kDomainPrefix, config.generator_key,
            config.algorithm_version, hostname);

        std::size_t planet_index = 0;
        for (const PlanetInputs& planet : host.planets) {
            const std::uint64_t body_subseed =
                derive_body_subseed(system_subseed, planet_index);
            drafts.push_back(process_planet(host, planet, body_subseed));
            ++planet_index;
        }
    }
    return drafts;
}

} // namespace kepler::generation