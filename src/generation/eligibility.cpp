// K1007-007: eligibility evaluation implementation. See eligibility.hpp.
// Pure: no I/O, no DB, no clock, no unordered-container iteration in any
// output ordering (REQ-007-006).

#include "generation/eligibility.hpp"

#include <algorithm>
#include <format>
#include <set>
#include <string>

namespace kepler::generation {
namespace {

// Canonical basis text for the evaluated host-mass observation (the sha256
// input of `basis_hash`; deterministic rendering, shortest-round-trip
// doubles).
std::string canonical_basis_text(const HostInputs& host) {
    std::string text;
    text += std::format("hostname={}\n", host.hostname);
    text += std::format("property=st_mass\n");
    switch (host.st_mass.state) {
    case ValueState::Observed:
        text += std::format("state=observed value={} unit={}\n",
                            *host.st_mass.value,
                            host.st_mass.unit.value_or("<none>"));
        if (host.st_mass.uncertainty) {
            text += std::format("uncertainty={}\n", *host.st_mass.uncertainty);
        }
        break;
    case ValueState::Malformed:
        text += std::format("state=malformed note={}\n", host.st_mass.note);
        break;
    case ValueState::Missing:
        text += "state=missing\n";
        break;
    }
    return text;
}

EligibilityRecord make_record(const HostInputs& host,
                              EligibilityDecision decision,
                              std::string reason_code,
                              std::string reason_detail,
                              const GenerationConfig& config) {
    EligibilityRecord record;
    record.hostname = host.hostname;
    record.decision = decision;
    record.reason_code = std::move(reason_code);
    record.reason_detail = std::move(reason_detail);
    if (!host.st_mass.source_observation_key.empty()) {
        record.basis_keys.push_back(host.st_mass.source_observation_key);
    }
    const std::string basis = canonical_basis_text(host);
    record.basis_hash = catalog::Sha256::hex_of(basis);
    record.policy_version = config.eligibility_policy_version;
    return record;
}

} // namespace

EligibilityResult evaluate_eligibility(const std::vector<HostInputs>& hosts,
                                       const GenerationConfig& config) {
    EligibilityResult result;

    // Canonical order: hostname byte-ascending. Duplicates are kept and
    // recorded (first occurrence evaluated, later ones excluded with
    // duplicate_hostname — records are never deleted, R-ELIG-02).
    std::vector<const HostInputs*> ordered;
    ordered.reserve(hosts.size());
    for (const HostInputs& host : hosts) {
        ordered.push_back(&host);
    }
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const HostInputs* a, const HostInputs* b) {
                         return a->hostname < b->hostname;
                     });

    std::set<std::string> seen;
    for (const HostInputs* host_ptr : ordered) {
        const HostInputs& host = *host_ptr;

        if (host.hostname.empty()) {
            result.decisions.push_back(
                make_record(host, EligibilityDecision::Excluded,
                            kReasonMissingHostname, "empty hostname identity",
                            config));
            continue;
        }
        if (!seen.insert(host.hostname).second) {
            result.decisions.push_back(
                make_record(host, EligibilityDecision::Excluded,
                            kReasonDuplicateHostname,
                            "hostname appears more than once in the input "
                            "set; the first occurrence is evaluated, "
                            "this record is kept (never deleted)",
                            config));
            continue;
        }

        const ObservedValue& mass = host.st_mass;
        switch (mass.state) {
        case ValueState::Missing:
            result.decisions.push_back(make_record(
                host, EligibilityDecision::Excluded, kReasonHostMassUnavailable,
                "host mass not reported (st_mass missing — never substituted "
                "with a placeholder; no 1 M_sun default exists)",
                config));
            continue;
        case ValueState::Malformed:
            result.decisions.push_back(make_record(
                host, EligibilityDecision::Excluded, kReasonHostMassMalformed,
                "host mass rejected by strict parsing: " + mass.note, config));
            continue;
        case ValueState::Observed:
            break;
        }

        // Observed: unit, finiteness, positivity, plausibility window.
        const bool unit_ok =
            mass.unit.has_value() && *mass.unit == "solar_mass";
        if (!unit_ok) {
            result.decisions.push_back(make_record(
                host, EligibilityDecision::Excluded, kReasonUnexpectedUnit,
                std::format("st_mass unit '{}' is not 'solar_mass'; values "
                            "are never silently reinterpreted",
                            mass.unit.value_or("<none>")),
                config));
            continue;
        }
        const double value = *mass.value;
        if (!std::isfinite(value) || value <= 0.0) {
            result.decisions.push_back(make_record(
                host, EligibilityDecision::Excluded, kReasonHostMassInvalid,
                std::format("observed host mass {} is not finite or not "
                            "positive",
                            value),
                config));
            continue;
        }
        if (value < config.min_plausible_host_mass_solar ||
            value > config.max_plausible_host_mass_solar) {
            result.decisions.push_back(make_record(
                host, EligibilityDecision::Excluded,
                kReasonHostMassOutOfRange,
                std::format("observed host mass {} M_sun outside the "
                            "documented plausibility window [{}, {}]",
                            value, config.min_plausible_host_mass_solar,
                            config.max_plausible_host_mass_solar),
                config));
            continue;
        }

        result.decisions.push_back(make_record(
            host, EligibilityDecision::Eligible, kReasonHostMassObserved,
            std::format("observed host mass {} M_sun within the plausibility "
                        "window",
                        value),
            config));
        result.eligible_hostnames.push_back(host.hostname);
    }
    return result;
}

} // namespace kepler::generation