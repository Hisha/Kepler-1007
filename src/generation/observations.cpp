// K1007-007: offline generation input adapter implementation.
// See observations.hpp for the contract. Pure: no I/O, no DB, no network.

#include "generation/observations.hpp"

#include <algorithm>
#include <map>

namespace kepler::generation {
namespace {

// Deterministic observation key (future catalog_observations binding shape):
// "<scope>:<external_object_id>:<property_key>".
std::string observation_key(catalog::ObservationScope scope,
                            std::string_view external_id,
                            std::string_view property) {
    const char* scope_token =
        scope == catalog::ObservationScope::System   ? "system"
        : scope == catalog::ObservationScope::Star   ? "star"
                                                     : "planet";
    std::string key(scope_token);
    key += ':';
    key.append(external_id);
    key += ':';
    key.append(property);
    return key;
}

// Indexes one system's observation records by (scope, property) for the
// external id under examination, and rejections by property.
struct PropertyIndex {
    // property -> record (first wins; each property has at most one main
    // row per subject by the mapping's construction)
    std::map<std::string, const catalog::ObservationRecord*> records;
    // property -> rejection (malformed/out-of-bounds: no row is emitted)
    std::map<std::string, const catalog::PropertyRejection*> rejections;
};

PropertyIndex index_for(const catalog::SystemNormalization& norm,
                        catalog::ObservationScope scope,
                        std::string_view external_id) {
    PropertyIndex index;
    for (const catalog::ObservationRecord& record : norm.observations) {
        if (record.scope != scope || record.external_object_id != external_id) {
            continue;
        }
        if (index.records.find(record.property_key) == index.records.end()) {
            index.records.emplace(record.property_key, &record);
        }
    }
    return index;
}

ObservedValue map_value(PropertyIndex& index, std::string_view property,
                        catalog::ObservationScope scope,
                        std::string_view external_id) {
    ObservedValue result;
    const auto record_it = index.records.find(std::string(property));
    if (record_it == index.records.end()) {
        // No main row: a property-level rejection makes the value Malformed;
        // otherwise the property simply was not emitted (defensive Missing —
        // the mapping emits every orbital property for every selected
        // subject, so this is unreachable for selection-valid input).
        const auto rejection_it = index.rejections.find(std::string(property));
        if (rejection_it != index.rejections.end()) {
            result.state = ValueState::Malformed;
            result.note = rejection_it->second->reason + ": " +
                          rejection_it->second->detail;
        } else {
            result.state = ValueState::Missing;
        }
        return result;
    }
    const catalog::ObservationRecord& record = *record_it->second;
    result.source_observation_key =
        observation_key(scope, external_id, property);
    if (record.value_status == "not_reported" || !record.value_double) {
        result.state = ValueState::Missing;
        return result;
    }
    result.state = ValueState::Observed;
    result.value = record.value_double;
    result.unit = record.unit;
    result.uncertainty = record.uncertainty;
    return result;
}

} // namespace

bool build_generation_inputs(const catalog::Snapshot& snapshot,
                             const catalog::SelectionResult& selection,
                             const catalog::UnitConstants& constants,
                             GenerationInputs& out, std::string& error_out) {
    out.hosts.clear();
    error_out.clear();
    if (!selection.ok) {
        error_out = "selection is not ok: " + selection.error;
        return false;
    }
    out.hosts.reserve(selection.systems.size());
    for (const catalog::SelectedSystem& system : selection.systems) {
        catalog::SystemNormalization norm;
        std::vector<catalog::PropertyRejection> rejections;
        if (!catalog::normalize_system(system, snapshot, constants, norm,
                                       rejections, error_out)) {
            error_out = "normalization failed for '" + system.hostname +
                        "': " + error_out;
            out.hosts.clear();
            return false;
        }

        HostInputs host;
        host.hostname = system.hostname;

        // Rejection index for the host-star-scoped properties (star scope
        // uses the hostname as external id; rejections carry hostname only).
        auto star_rejections = std::map<std::string,
                                        const catalog::PropertyRejection*>{};
        for (const catalog::PropertyRejection& rejection : rejections) {
            if (rejection.pl_name.empty()) {
                star_rejections.emplace(rejection.property, &rejection);
            }
        }
        {
            PropertyIndex index = index_for(norm, catalog::ObservationScope::Star,
                                            system.hostname);
            index.rejections = star_rejections;
            host.st_mass = map_value(index, "st_mass",
                                     catalog::ObservationScope::Star,
                                     system.hostname);
        }

        // Planets are already ascending by pl_name (selection contract).
        host.planets.reserve(system.planets.size());
        for (const catalog::SelectedPlanet& planet : system.planets) {
            PlanetInputs inputs;
            inputs.pl_name = planet.pl_name;
            PropertyIndex index = index_for(norm,
                                            catalog::ObservationScope::Planet,
                                            planet.pl_name);
            for (const catalog::PropertyRejection& rejection : rejections) {
                if (rejection.pl_name == planet.pl_name) {
                    index.rejections.emplace(rejection.property, &rejection);
                }
            }
            inputs.pl_orbper = map_value(index, "pl_orbper",
                                         catalog::ObservationScope::Planet,
                                         planet.pl_name);
            inputs.pl_orbsmax = map_value(index, "pl_orbsmax",
                                          catalog::ObservationScope::Planet,
                                          planet.pl_name);
            inputs.pl_orbeccen = map_value(index, "pl_orbeccen",
                                           catalog::ObservationScope::Planet,
                                           planet.pl_name);
            inputs.pl_orbtper = map_value(index, "pl_orbtper",
                                          catalog::ObservationScope::Planet,
                                          planet.pl_name);
            inputs.pl_orbincl = map_value(index, "pl_orbincl",
                                          catalog::ObservationScope::Planet,
                                          planet.pl_name);
            inputs.pl_bmasse = map_value(index, "pl_bmasse",
                                         catalog::ObservationScope::Planet,
                                         planet.pl_name);
            host.planets.push_back(std::move(inputs));
        }
        out.hosts.push_back(std::move(host));
    }
    // Selection systems arrive in slot order (reserved first); canonicalize
    // by hostname ascending so every downstream stage is order-independent
    // (REQ-007-001 deterministic selection).
    std::stable_sort(out.hosts.begin(), out.hosts.end(),
                     [](const HostInputs& a, const HostInputs& b) {
                         return a.hostname < b.hostname;
                     });
    return true;
}

} // namespace kepler::generation