#include "universe_generation/universe_generation.hpp"

#include "catalog/sha256.hpp"
#include "generation/rng.hpp"

#include <cmath>
#include <format>
#include <limits>

namespace kepler::universe_generation {

bool Config::validate(std::string& error_out) const {
    if (target_system_count < 1 ||
        target_system_count > kMaximumTargetSystemCount) {
        error_out = "target system count must be in [1, 1000000]";
        return false;
    }
    if (batch_size < 1 || batch_size > 4096) {
        error_out = "batch size must be in [1, 4096]";
        return false;
    }
    if (policy_version.empty() || policy_version.size() > 64) {
        error_out = "policy version must be 1-64 bytes";
        return false;
    }
    if (seed > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        error_out = "seed must be in [0, INT64_MAX] for durable SDK round-trip";
        return false;
    }
    error_out.clear();
    return true;
}

std::string Config::identity() const {
    // Deliberately excludes target_system_count and batch_size: changing
    // either operational setting cannot change canonical system content.
    const std::string text = std::format(
        "generator_key={}\ngenerator_version={}\npolicy_version={}\nseed={}\n",
        kGeneratorKey, kGeneratorVersion, policy_version, seed);
    return catalog::Sha256::hex_of(text);
}

SystemDefinition generate_system(std::uint64_t ordinal, const Config& config) {
    SystemDefinition out;
    out.ordinal = ordinal;
    out.stable_key = std::format("SYN-{:07}", ordinal);
    out.star_designation = out.stable_key + "-A";
    out.system_seed = generation::derive_system_subseed(
        config.seed, "k1007-universe-v1", kGeneratorKey,
        config.policy_version, out.stable_key);
    generation::SeededStream rng(out.system_seed);
    const double solar_mass_kg = 1.98847e30;
    const double solar_radius_m = 6.957e8;
    const double mass_solar = rng.uniform_range(0.55, 1.35);
    out.star_mass_kg = mass_solar * solar_mass_kg;
    out.star_radius_m = std::pow(mass_solar, 0.8) * solar_radius_m;
    out.star_temperature_k = rng.uniform_range(3800.0, 7200.0);
    out.canonical_text = std::format(
        "format=1\npolicy={}\nordinal={}\nstable_key={}\nstar={}\n"
        "system_seed={}\nstar_mass_kg={}\nstar_radius_m={}\n"
        "star_temperature_k={}\n",
        config.policy_version, out.ordinal, out.stable_key,
        out.star_designation, out.system_seed, out.star_mass_kg,
        out.star_radius_m, out.star_temperature_k);
    out.canonical_hash = catalog::Sha256::hex_of(out.canonical_text);
    return out;
}

std::vector<SystemDefinition> generate_batch(std::uint64_t first_ordinal,
                                             std::uint64_t last_ordinal,
                                             const Config& config) {
    std::vector<SystemDefinition> out;
    if (first_ordinal == 0 || last_ordinal < first_ordinal ||
        last_ordinal > kMaximumTargetSystemCount) {
        return out;
    }
    out.reserve(static_cast<std::size_t>(last_ordinal - first_ordinal + 1));
    for (std::uint64_t ordinal = first_ordinal; ordinal <= last_ordinal;
         ++ordinal) {
        out.push_back(generate_system(ordinal, config));
    }
    return out;
}

std::string batch_hash(const std::vector<SystemDefinition>& systems) {
    std::string text = "k1007-universe-batch-v1\n";
    for (const auto& system : systems) {
        text += std::to_string(system.ordinal);
        text += '|';
        text += system.canonical_hash;
        text += '\n';
    }
    return catalog::Sha256::hex_of(text);
}

} // namespace kepler::universe_generation
