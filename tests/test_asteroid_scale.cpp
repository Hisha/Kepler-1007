#include "asteroids/asteroid_generation.hpp"

#include "catalog/sha256.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <iostream>
#include <string>
#include <sys/resource.h>

namespace {

kepler::asteroids::SystemInput make_input(std::uint64_t ordinal) {
    using namespace kepler::asteroids;
    SystemInput input;
    input.stable_key = std::format("SYN-{:07}", ordinal);
    input.host_mode = HostMode::SingleStar;
    input.hosts.push_back(
        {input.stable_key + "-A", 1.98847e30, 6.957e8, 0.0,
         50.0 * 1.495978707e11});
    return input;
}

kepler::asteroids::Config scale_config() {
    kepler::asteroids::Config config;
    config.maximum_fields = 1;
    config.maximum_pockets = 2;
    config.minimum_nodes = 10;
    config.maximum_nodes = 12;
    config.maximum_width_fraction = 0.04;
    config.minimum_width_fraction = 0.02;
    config.field_clearance_fraction = 0.0;
    config.field_count_probabilities.fill(0.0);
    config.field_count_probabilities[0] = 0.75;
    config.field_count_probabilities[1] = 0.25;
    return config;
}

std::string prefix_digest(std::uint64_t count, std::uint64_t batch_size,
                          const kepler::asteroids::Config& config) {
    kepler::catalog::Sha256 digest;
    const kepler::asteroids::Constants constants{
        6.67430e-11, 1.495978707e11, 1.98847e30};
    for (std::uint64_t first = 1; first <= count; first += batch_size) {
        const auto last = std::min(count, first + batch_size - 1);
        for (auto ordinal = first; ordinal <= last; ++ordinal) {
            kepler::asteroids::SystemResult result;
            std::string error;
            if (!kepler::asteroids::generate_system(
                    make_input(ordinal), config, constants, result, error)) {
                std::cerr << "generation failed at " << ordinal << ": "
                          << error << '\n';
                return {};
            }
            const std::string record = result.canonical_hash + '\n';
            digest.update(record.data(), record.size());
        }
    }
    return digest.hex_digest();
}

} // namespace

int main() {
    using clock = std::chrono::steady_clock;
    const auto started = clock::now();
    const auto config = scale_config();
    const kepler::asteroids::Constants constants{
        6.67430e-11, 1.495978707e11, 1.98847e30};
    constexpr std::array<std::uint64_t, 4> kTargets{101, 1000, 10000, 100000};
    std::array<kepler::catalog::Sha256, kTargets.size()> digests;
    std::array<std::uint64_t, kTargets.size()> fields{};
    std::array<std::uint64_t, kTargets.size()> nodes{};
    constexpr std::uint64_t kBatch = 64;

    for (std::uint64_t first = 1; first <= kTargets.back(); first += kBatch) {
        const auto last = std::min(kTargets.back(), first + kBatch - 1);
        for (auto ordinal = first; ordinal <= last; ++ordinal) {
            kepler::asteroids::SystemResult result;
            std::string error;
            if (!kepler::asteroids::generate_system(
                    make_input(ordinal), config, constants, result, error)) {
                std::cerr << "scale generation failed at " << ordinal << ": "
                          << error << '\n';
                return 1;
            }
            const std::string record = result.canonical_hash + '\n';
            for (std::size_t target_index = 0;
                 target_index < kTargets.size(); ++target_index) {
                if (ordinal <= kTargets[target_index]) {
                    digests[target_index].update(record.data(), record.size());
                    fields[target_index] += result.fields.size();
                    for (const auto& field : result.fields)
                        for (const auto& pocket : field.pockets)
                            nodes[target_index] += pocket.nodes.size();
                }
            }
        }
    }

    std::array<std::string, kTargets.size()> hashes;
    for (std::size_t i = 0; i < hashes.size(); ++i)
        hashes[i] = digests[i].hex_digest();
    for (std::size_t i = 1; i < hashes.size(); ++i) {
        if (hashes[i] == hashes[i - 1]) {
            std::cerr << "unexpected identical scale prefix digests\n";
            return 1;
        }
    }
    const std::string batch_one = prefix_digest(1000, 1, config);
    const std::string target_101 = prefix_digest(101, 7, config);
    const std::string target_1000 = prefix_digest(1000, 64, config);
    const std::string batch_seven = prefix_digest(1000, 7, config);
    const std::string batch_sixty_four = prefix_digest(1000, 64, config);
    const std::string batch_two_fifty_six = prefix_digest(1000, 256, config);
    if (target_101 != hashes[0] || target_1000 != hashes[1] ||
        batch_one.empty() || batch_one != batch_seven ||
        batch_one != batch_sixty_four ||
        batch_one != batch_two_fifty_six) {
        std::cerr << "batch partition changed the first 1,000 systems\n";
        return 1;
    }

    struct rusage usage {};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        std::cerr << "getrusage failed\n";
        return 1;
    }
    const auto elapsed =
        std::chrono::duration<double>(clock::now() - started).count();
    for (std::size_t i = 0; i < kTargets.size(); ++i) {
        std::cout << "systems=" << kTargets[i] << " fields=" << fields[i]
                  << " nodes=" << nodes[i] << " prefix_sha256=" << hashes[i]
                  << '\n';
    }
    std::cout << "batch_prefix_1000=" << batch_one
              << " batch_sizes=1,7,64,256\n"
              << "elapsed_seconds=" << elapsed
              << " peak_rss_kib=" << usage.ru_maxrss << '\n';
    return 0;
}
