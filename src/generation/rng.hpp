#pragma once

// K1007-007: deterministic RNG wrappers (pure, no global state).
//
// Architecture-proposal §3.2: engine `std::mt19937_64` (fully specified by
// the C++ standard), `splitmix64` for domain separation, and the fixed
// subseed derivation
//   subseed(system) = splitmix64(seed ^ splitmix64(FNV-1a(
//       "k1007-gen-v1|" + generator_key + "|" + version + "|" + identity)))
//   subseed(body)   = splitmix64(subseed(system) ^ body_index)
// Every draw names its (stream, key) via the caller's provenance/flags.
// Uniform conversion is fully specified: u = (x >> 11) * 2^-53 — independent
// of distribution-implementation details. No global RNG, no clock, no
// environment values (REQ-007-006).

#include <cstdint>
#include <random>
#include <string>
#include <string_view>

namespace kepler::generation {

// FNV-1a 64-bit test vectors (published values):
//   ""      -> 0xcbf29ce484222325 (offset basis)
//   "a"     -> 0xaf63dc4c8601ec8c
//   "foobar"-> 0x85944171f73967e8
// Pinned by unit tests.
inline constexpr std::uint64_t kFnvOffsetBasis64 = 0xcbf29ce484222325ULL;
inline constexpr std::uint64_t kFnvPrime64 = 0x100000001b3ULL;

inline std::uint64_t fnv1a_64(std::string_view text) {
    std::uint64_t hash = kFnvOffsetBasis64;
    for (const char c : text) {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(c));
        hash *= kFnvPrime64;
    }
    return hash;
}

// splitmix64 mixing step (fixed, published algorithm — Steele et al. 2014).
inline std::uint64_t splitmix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

// Subseed derivation (architecture-proposal §3.2). `domain_prefix` is the
// fixed namespace string ("k1007-gen-v1" by convention).
inline std::uint64_t derive_system_subseed(std::uint64_t seed,
                                           std::string_view domain_prefix,
                                           std::string_view generator_key,
                                           std::string_view version,
                                           std::string_view system_identity) {
    std::string text;
    text.reserve(domain_prefix.size() + generator_key.size() + version.size() +
                 system_identity.size() + 3);
    text.append(domain_prefix);
    text += '|';
    text.append(generator_key);
    text += '|';
    text.append(version);
    text += '|';
    text.append(system_identity);
    return splitmix64(seed ^ splitmix64(fnv1a_64(text)));
}

inline std::uint64_t derive_body_subseed(std::uint64_t system_subseed,
                                         std::uint64_t body_index) {
    return splitmix64(system_subseed ^ body_index);
}

// One named deterministic stream. Constructed from a subseed; every method
// advances the stream in a fixed call order chosen by the caller (the order
// is part of the algorithm version).
class SeededStream {
public:
    explicit SeededStream(std::uint64_t subseed) : engine_(subseed) {}

    // Raw 64-bit draw.
    std::uint64_t draw_u64() { return engine_(); }

    // Uniform in [0, 1): 53 random bits, fully specified conversion.
    double uniform_unit() {
        return static_cast<double>(engine_() >> 11) *
               (1.0 / 9007199254740992.0); // 2^-53
    }

    // Uniform angle in [0, 360) degrees.
    double uniform_angle_deg() { return uniform_unit() * 360.0; }

    // Uniform value in [lo, hi).
    double uniform_range(double lo, double hi) {
        return lo + (hi - lo) * uniform_unit();
    }

private:
    std::mt19937_64 engine_;
};

} // namespace kepler::generation