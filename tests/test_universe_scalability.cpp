#include "catalog/sha256.hpp"
#include "universe_generation/universe_generation.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

int checks = 0;
int failures = 0;
void check(bool condition, const char* name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << '\n';
    }
}

std::string digest_range(std::uint64_t first, std::uint64_t last,
                         std::size_t batch_size,
                         const kepler::universe_generation::Config& base,
                         std::size_t& peak_retained) {
    std::string canonical;
    for (std::uint64_t begin = first; begin <= last;) {
        const auto end = std::min<std::uint64_t>(
            last, begin + static_cast<std::uint64_t>(batch_size) - 1);
        auto batch = kepler::universe_generation::generate_batch(begin, end, base);
        peak_retained = std::max(peak_retained, batch.size());
        for (const auto& system : batch) {
            canonical += system.canonical_hash;
            canonical += '\n';
        }
        begin = end + 1;
    }
    return kepler::catalog::Sha256::hex_of(canonical);
}

} // namespace

int main() {
    using namespace kepler::universe_generation;
    Config c;
    std::string error;
    check(c.validate(error), "default-config-valid");
    check(c.target_system_count == 101, "101-is-default-fixture");
    c.target_system_count = 1'000'000;
    check(c.validate(error), "one-million-valid-design-target");
    c.target_system_count = 1'000'001;
    check(!c.validate(error), "above-one-million-rejected");
    c.target_system_count = 0;
    check(!c.validate(error), "zero-rejected");
    c.target_system_count = 101;
    c.seed = UINT64_MAX;
    check(!c.validate(error), "seed-overflow-rejected-clearly");

    Config small;
    small.target_system_count = 1'000;
    Config large = small;
    large.target_system_count = 10'000;
    large.batch_size = 7;
    large.fault_after_batches = 3;
    check(small.identity() == large.identity(),
          "target-and-batch-excluded-from-config-identity");
    for (std::uint64_t ordinal : {102ULL, 500ULL, 1'000ULL}) {
        const auto a = generate_system(ordinal, small);
        const auto b = generate_system(ordinal, large);
        check(a.canonical_text == b.canonical_text,
              "shared-system-target-independent");
        check(a.canonical_hash == b.canonical_hash,
              "shared-system-hash-target-independent");
    }

    std::size_t peak1 = 0, peak7 = 0, peak64 = 0;
    const auto d1 = digest_range(102, 10'000, 1, small, peak1);
    const auto d7 = digest_range(102, 10'000, 7, small, peak7);
    const auto d64 = digest_range(102, 10'000, 64, small, peak64);
    check(d1 == d7 && d7 == d64, "batch-size-invariant-1-7-64");
    check(peak1 == 1 && peak7 == 7 && peak64 == 64,
          "bounded-retained-batch-size");

    // Interruption after an arbitrary completed batch and resume from the
    // durable next ordinal must equal one uninterrupted stream.
    std::size_t peak_resume = 0;
    std::string resumed;
    for (const auto& part : {std::pair{102ULL, 4320ULL},
                             std::pair{4321ULL, 10'000ULL}}) {
        for (std::uint64_t begin = part.first; begin <= part.second;) {
            const auto end = std::min<std::uint64_t>(part.second, begin + 6);
            auto batch = generate_batch(begin, end, small);
            peak_resume = std::max(peak_resume, batch.size());
            for (const auto& system : batch) resumed += system.canonical_hash + "\n";
            begin = end + 1;
        }
    }
    check(kepler::catalog::Sha256::hex_of(resumed) == d7,
          "interrupted-resume-equals-uninterrupted");

    std::set<std::string> keys;
    std::set<std::string> hashes;
    std::set<std::uint64_t> seeds;
    for (std::uint64_t ordinal = 102; ordinal <= 100'000; ++ordinal) {
        const auto system = generate_system(ordinal, small);
        keys.insert(system.stable_key);
        hashes.insert(system.canonical_hash);
        seeds.insert(system.system_seed);
    }
    check(keys.size() == 99'899, "no-key-collisions-at-100000");
    check(hashes.size() == 99'899, "no-content-collisions-at-100000");
    check(seeds.size() == 99'899, "no-seed-collisions-at-100000");

    // Input iteration changes cannot change canonical output once the stable
    // ordinal ordering contract is applied.
    auto shuffled = generate_batch(102, 1000, small);
    std::reverse(shuffled.begin(), shuffled.end());
    std::sort(shuffled.begin(), shuffled.end(), [](const auto& a, const auto& b) {
        return a.ordinal < b.ordinal;
    });
    std::string reordered;
    for (const auto& system : shuffled) reordered += system.canonical_hash + "\n";
    std::size_t peak_ordered = 0;
    check(kepler::catalog::Sha256::hex_of(reordered) ==
              digest_range(102, 1000, 64, small, peak_ordered),
          "input-iteration-order-independent");

    std::cout << "universe scalability: checks=" << checks
              << " failures=" << failures
              << " digest_10000=" << d64
              << " collision_test_max=100000 peak_batch=" << peak64 << '\n';
    return failures == 0 ? 0 : 1;
}
