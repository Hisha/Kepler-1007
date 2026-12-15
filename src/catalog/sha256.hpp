#pragma once

// K1007-004 Phase B: self-contained SHA-256 (FIPS 180-4) for snapshot cache
// checksums and cache metadata. Deliberately a standalone copy of the
// algorithm (the K1007-003 migration runner keeps its own private copy; this
// module must not depend on or modify K1007-003 code). Covered by NIST test
// vectors in the catalog test suite.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace kepler::catalog {

class Sha256 {
public:
    void update(const void* data, std::size_t size) {
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        length_bits_ += static_cast<std::uint64_t>(size) * 8ULL;
        while (size > 0) {
            const std::size_t room = 64U - buffer_len_;
            const std::size_t take = size < room ? size : room;
            std::memcpy(buffer_ + buffer_len_, bytes, take);
            buffer_len_ += take;
            bytes += take;
            size -= take;
            if (buffer_len_ == 64U) {
                transform(state_, buffer_);
                buffer_len_ = 0;
            }
        }
    }

    // Finalizes the digest. Call once per update sequence; the object may
    // not be reused afterwards.
    std::string hex_digest() {
        const std::uint64_t bit_len = length_bits_;
        const std::size_t index = buffer_len_; // 0..63
        // Padding: 0x80, zeros, 8-byte big-endian bit length; the padded
        // message ends at the next multiple of 64.
        const std::size_t total = (index <= 55) ? 64U : 128U;
        std::uint8_t block[128];
        std::memcpy(block, buffer_, index);
        block[index] = 0x80;
        std::memset(block + index + 1, 0, total - index - 9);
        for (std::size_t i = 0; i < 8; ++i) {
            block[total - 8 + i] =
                static_cast<std::uint8_t>((bit_len >> (8 * (7 - i))) & 0xFFULL);
        }
        for (std::size_t off = 0; off < total; off += 64) {
            transform(state_, block + off);
        }

        static constexpr std::array<char, 16> kHex = {
            '0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'};
        std::string out;
        out.reserve(64);
        for (std::uint32_t word : state_) {
            for (int shift = 28; shift >= 0; shift -= 4) {
                out.push_back(kHex[(word >> shift) & 0xFU]);
            }
        }
        return out;
    }

    static std::string hex_of(const std::string& text) {
        Sha256 hasher;
        hasher.update(text.data(), text.size());
        return hasher.hex_digest();
    }

private:
    static void transform(std::array<std::uint32_t, 8>& state,
                          const std::uint8_t* chunk) {
        static constexpr std::array<std::uint32_t, 64> K = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
            0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
            0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
            0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
            0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
            0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
            0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
            0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
            0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(chunk[i * 4]) << 24) |
                   (static_cast<std::uint32_t>(chunk[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(chunk[i * 4 + 2]) << 8) |
                   (static_cast<std::uint32_t>(chunk[i * 4 + 3]));
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const auto s0 = [](std::uint32_t x) {
                return ((x >> 7) | (x << 25)) ^ ((x >> 18) | (x << 14)) ^
                       (x >> 3);
            };
            const auto s1 = [](std::uint32_t x) {
                return ((x >> 17) | (x << 15)) ^ ((x >> 19) | (x << 13)) ^
                       (x >> 10);
            };
            w[i] = s1(w[i - 2]) + w[i - 7] + s0(w[i - 15]) + w[i - 16];
        }
        std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (std::size_t i = 0; i < 64; ++i) {
            const auto S1 = [](std::uint32_t x) {
                return ((x >> 6) | (x << 26)) ^ ((x >> 11) | (x << 21)) ^
                       ((x >> 25) | (x << 7));
            };
            const auto S0 = [](std::uint32_t x) {
                return ((x >> 2) | (x << 30)) ^ ((x >> 13) | (x << 19)) ^
                       ((x >> 22) | (x << 10));
            };
            const auto ch = [&](std::uint32_t x, std::uint32_t y,
                                std::uint32_t z) {
                return (x & y) ^ (~x & z);
            };
            const auto maj = [&](std::uint32_t x, std::uint32_t y,
                                 std::uint32_t z) {
                return (x & y) ^ (x & z) ^ (y & z);
            };
            const std::uint32_t t1 = h + S1(e) + ch(e, f, g) + K[i] + w[i];
            const std::uint32_t t2 = S0(a) + maj(a, b, c);
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    std::array<std::uint32_t, 8> state_{0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u,
                                        0xa54ff53au, 0x510e527fu, 0x9b05688cu,
                                        0x1f83d9abu, 0x5be0cd19u};
    std::uint8_t buffer_[64]{};
    std::size_t buffer_len_{0};
    std::uint64_t length_bits_{0};
};

} // namespace kepler::catalog