#include "catalog/sha256.hpp"
#include "universe_generation/population.hpp"
#include "universe_generation/universe_generation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <sys/resource.h>
#include <vector>

namespace {

using namespace kepler::universe_generation::population;

SystemInput make_input(std::uint64_t ordinal) {
    const auto v1 = kepler::universe_generation::generate_system(
        ordinal, kepler::universe_generation::Config{});
    return {ordinal, v1.stable_key, v1.canonical_hash, v1.star_mass_kg,
            v1.star_radius_m, v1.star_temperature_k};
}

bool digest_prefix(std::uint64_t count, std::size_t batch_size,
                   const Config& config,
                   const GenerationConstants& constants,
                   std::string& digest, std::size_t& peak_retained,
                   double& seconds, std::vector<std::string>& checkpoints,
                   std::string& error) {
    static constexpr std::uint64_t kCheckpoints[] = {101, 1000, 10000, 100000};
    kepler::catalog::Sha256 hasher;
    const std::string header = "k1007-synthetic-population-prefix-v1\n";
    hasher.update(header.data(), header.size());
    const auto start = std::chrono::steady_clock::now();
    for (std::uint64_t first = 102; first <= 101 + count;) {
        const auto last = std::min<std::uint64_t>(
            101 + count, first + static_cast<std::uint64_t>(batch_size) - 1);
        std::vector<SystemPopulation> batch;
        batch.reserve(static_cast<std::size_t>(last - first + 1));
        for (std::uint64_t ordinal = first; ordinal <= last; ++ordinal) {
            SystemPopulation population;
            if (!generate_system_population(make_input(ordinal), config,
                                            constants, population, error)) {
                return false;
            }
            batch.push_back(std::move(population));
        }
        peak_retained = std::max(peak_retained, batch.size());
        for (const SystemPopulation& population : batch) {
            const std::string record =
                std::to_string(population.ordinal) + "|" +
                population.canonical_hash + "\n";
            hasher.update(record.data(), record.size());
            const std::uint64_t completed = population.ordinal - 101;
            if (std::find(std::begin(kCheckpoints), std::end(kCheckpoints),
                          completed) != std::end(kCheckpoints)) {
                auto prefix = hasher;
                checkpoints.push_back(prefix.hex_digest());
            }
        }
        first = last + 1;
    }
    seconds = std::chrono::duration<double>(
                  std::chrono::steady_clock::now() - start)
                  .count();
    digest = hasher.hex_digest();
    return true;
}

} // namespace

int main() {
    Config config;
    GenerationConstants constants{6.67430e-11, 1.98847e30, 6.957e8,
                                  5.9722e24, 1.495978707e11, 3.828e26};
    std::string error;
    std::vector<std::string> checkpoints;
    std::size_t peak_batch = 0;
    double elapsed_100000 = 0.0;
    std::string reference_100000;
    if (!digest_prefix(100000, 64, config, constants, reference_100000,
                       peak_batch, elapsed_100000, checkpoints, error)) {
        std::cerr << "scale generation failed: " << error << '\n';
        return 1;
    }
    if (checkpoints.size() != 4) {
        std::cerr << "missing prefix checkpoints\n";
        return 1;
    }
    for (std::size_t i = 0; i < checkpoints.size(); ++i) {
        std::cout << "scale_systems="
                  << std::array<std::uint64_t, 4>{101, 1000, 10000, 100000}[i]
                  << " batch_size=64 digest=" << checkpoints[i] << '\n';
    }

    for (const std::size_t batch_size : {1U, 7U, 256U}) {
        std::string digest;
        std::size_t retained = 0;
        double seconds = 0.0;
        std::vector<std::string> ignored_checkpoints;
        if (!digest_prefix(1000, batch_size, config, constants, digest,
                           retained, seconds, ignored_checkpoints, error)) {
            std::cerr << "batch invariance generation failed: " << error << '\n';
            return 1;
        }
        if (digest != checkpoints[1] ||
            retained > batch_size) {
            std::cerr << "batch invariance failed at batch_size="
                      << batch_size << '\n';
            return 1;
        }
        peak_batch = std::max(peak_batch, retained);
        std::cout << "batch_invariance_systems=1000 batch_size=" << batch_size
                  << " digest=" << digest << " peak_retained=" << retained
                  << " seconds=" << seconds << '\n';
    }

    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        std::cerr << "getrusage failed\n";
        return 2;
    }
    if (reference_100000 != checkpoints.back() || peak_batch > 256) {
        std::cerr << "scale checkpoints or bounded batch accounting failed\n";
        return 1;
    }
    std::cout << "scale_status=pass peak_retained_systems=" << peak_batch
              << " peak_rss_kb=" << usage.ru_maxrss
              << " elapsed_100000_seconds=" << elapsed_100000 << '\n';
    return 0;
}
