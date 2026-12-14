// K1007-003 Phase B: migration runner implementation (plan §5).
// See header for semantics. Contains no destructive SQL.

#include "db/migration_runner.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace kepler::db {
namespace {

// ── SHA-256 (FIPS 180-4) over file bytes ───────────────────────────────────

constexpr std::array<std::uint32_t, 64> kSha256K = {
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

inline std::uint32_t rotr(std::uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32U - bits));
}

struct Sha256Context {
    std::uint32_t state[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u,
                              0xa54ff53au, 0x510e527fu, 0x9b05688cu,
                              0x1f83d9abu, 0x5be0cd19u};
    std::array<std::uint8_t, 64> buffer{};
    std::size_t buffer_len{0};
    std::uint64_t total_bytes{0};

    void transform(const std::uint8_t* block) {
        std::uint32_t w[64];
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(block[i * 4]) << 24) |
                   (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<std::uint32_t>(block[i * 4 + 3]);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^
                                     (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^
                                     (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 =
                h + s1 + ch + kSha256K[i] + w[i];
            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = s0 + maj;
            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }

    void update(const std::uint8_t* data, std::size_t len) {
        total_bytes += len;
        while (len > 0) {
            const std::size_t take =
                std::min(len, static_cast<std::size_t>(64) - buffer_len);
            std::memcpy(buffer.data() + buffer_len, data, take);
            buffer_len += take;
            data += take;
            len -= take;
            if (buffer_len == 64) {
                transform(buffer.data());
                buffer_len = 0;
            }
        }
    }

    void finish(std::uint8_t out[32]) {
        const std::uint64_t bit_len = total_bytes * 8ULL;
        const std::uint8_t pad = 0x80;
        update(&pad, 1);
        const std::uint8_t zero = 0x00;
        while (buffer_len != 56) {
            update(&zero, 1);
        }
        std::uint8_t len_bytes[8];
        for (int i = 0; i < 8; ++i) {
            len_bytes[i] = static_cast<std::uint8_t>(
                (bit_len >> (56 - 8 * i)) & 0xffULL);
        }
        // Bypass the length accounting for the padding bytes already added.
        for (int i = 0; i < 8; ++i) {
            buffer[buffer_len++] = len_bytes[i];
        }
        transform(buffer.data());
        buffer_len = 0;
        for (std::size_t i = 0; i < 8; ++i) {
            out[i * 4] = static_cast<std::uint8_t>((state[i] >> 24) & 0xff);
            out[i * 4 + 1] = static_cast<std::uint8_t>((state[i] >> 16) & 0xff);
            out[i * 4 + 2] = static_cast<std::uint8_t>((state[i] >> 8) & 0xff);
            out[i * 4 + 3] = static_cast<std::uint8_t>(state[i] & 0xff);
        }
    }
};

} // namespace

bool sha256_file_hex(const std::string& path, std::string& out_hex,
                     std::string& error_out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error_out = "cannot open migration file for hashing: " + path;
        return false;
    }
    Sha256Context ctx;
    std::vector<std::uint8_t> chunk(64U * 1024U);
    for (;;) {
        file.read(reinterpret_cast<char*>(chunk.data()),
                  static_cast<std::streamsize>(chunk.size()));
        const std::streamsize got = file.gcount();
        if (got <= 0) {
            break;
        }
        ctx.update(chunk.data(), static_cast<std::size_t>(got));
        if (file.eof()) {
            break;
        }
        if (!file) {
            error_out = "read error while hashing: " + path;
            return false;
        }
    }
    if (!file && !file.eof()) {
        error_out = "read error while hashing: " + path;
        return false;
    }
    std::uint8_t digest[32];
    ctx.finish(digest);
    constexpr char kHex[] = "0123456789abcdef";
    out_hex.clear();
    out_hex.reserve(64);
    for (std::size_t i = 0; i < 32; ++i) {
        out_hex.push_back(kHex[digest[i] >> 4]);
        out_hex.push_back(kHex[digest[i] & 0x0f]);
    }
    return true;
}

std::vector<std::string> split_sql_statements(std::string_view text) {
    std::vector<std::string> statements;
    std::string current;
    enum class State { Normal, SingleQuote, DoubleQuote, Backtick,
                       LineComment, BlockComment } state = State::Normal;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        const char next = i + 1 < text.size() ? text[i + 1] : '\0';
        switch (state) {
        case State::Normal:
            if (c == '\'' || c == '"' || c == '`') {
                state = c == '\'' ? State::SingleQuote
                                  : (c == '"' ? State::DoubleQuote
                                              : State::Backtick);
                current.push_back(c);
            } else if (c == '-' && next == '-') {
                state = State::LineComment;
                current.push_back(c);
                current.push_back(next);
                ++i;
            } else if (c == '/' && next == '*') {
                state = State::BlockComment;
                current.push_back(c);
                current.push_back(next);
                ++i;
            } else if (c == ';') {
                if (!std::all_of(current.begin(), current.end(),
                                 [](unsigned char ch) {
                                     return std::isspace(ch) != 0;
                                 })) {
                    statements.push_back(std::move(current));
                    current.clear();
                }
            } else {
                current.push_back(c);
            }
            break;
        case State::SingleQuote:
        case State::DoubleQuote:
        case State::Backtick:
            current.push_back(c);
            if (c == '\\' && state != State::Backtick && next != '\0') {
                // SQL string escape (backslash or doubled quote handled
                // naturally: '' stays inside the quote).
                current.push_back(next);
                ++i;
            } else if (c == '\'' && state == State::SingleQuote &&
                       next == '\'') {
                current.push_back(next);
                ++i;
            } else if ((state == State::SingleQuote && c == '\'') ||
                       (state == State::DoubleQuote && c == '"') ||
                       (state == State::Backtick && c == '`')) {
                state = State::Normal;
            }
            break;
        case State::LineComment:
            current.push_back(c);
            if (c == '\n') {
                state = State::Normal;
            }
            break;
        case State::BlockComment:
            current.push_back(c);
            if (c == '*' && next == '/') {
                current.push_back(next);
                ++i;
                state = State::Normal;
            }
            break;
        }
    }
    if (!std::all_of(current.begin(), current.end(),
                     [](unsigned char ch) {
                         return std::isspace(ch) != 0;
                     })) {
        statements.push_back(std::move(current));
    }
    return statements;
}

namespace {

const std::regex kMigrationNamePattern(R"(^V(\d{3})__(.+)\.sql$)");

} // namespace

bool discover_migration_files(const std::string& directory,
                              std::vector<MigrationFile>& out_files,
                              std::string& error_out) {
    out_files.clear();
    std::error_code ec;
    if (!std::filesystem::is_directory(directory, ec)) {
        error_out = "migrations directory does not exist: " + directory;
        return false;
    }
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const std::string name = entry.path().filename().string();
        std::smatch match;
        if (!std::regex_match(name, match, kMigrationNamePattern)) {
            error_out = "migration filename does not match V###__name.sql: " +
                        name;
            return false;
        }
        MigrationFile file;
        file.version = static_cast<std::uint32_t>(
            std::stoul(match[1].str()));
        file.name = match[2].str();
        file.path = entry.path().string();
        out_files.push_back(std::move(file));
    }
    std::sort(out_files.begin(), out_files.end(),
              [](const MigrationFile& a, const MigrationFile& b) {
                  return a.version < b.version;
              });
    for (std::size_t i = 1; i < out_files.size(); ++i) {
        if (out_files[i].version == out_files[i - 1].version) {
            error_out = "duplicate migration version: " +
                        std::to_string(out_files[i].version);
            return false;
        }
    }
    return true;
}

MigrationRunReport run_migrations(IMigrationConnection& connection,
                                  const std::string& directory,
                                  std::string_view tool_id) {
    MigrationRunReport report;

    // Bootstrap the history table (idempotent).
    {
        std::string failure;
        const std::string bootstrap =
            "CREATE TABLE IF NOT EXISTS schema_migrations ("
            "version INT UNSIGNED NOT NULL, "
            "name VARCHAR(128) CHARACTER SET ascii COLLATE ascii_bin NOT NULL, "
            "checksum_hex CHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL, "
            "applied_at DATETIME(6) NOT NULL DEFAULT CURRENT_TIMESTAMP(6), "
            "tool_id VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL, "
            "PRIMARY KEY (version)"
            ") ENGINE=InnoDB";
        if (!connection.execute(bootstrap, failure)) {
            report.status = MigrationRunStatus::SetupFailure;
            report.error = "failed to bootstrap schema_migrations: " + failure;
            return report;
        }
    }

    std::vector<MigrationHistoryRow> history;
    std::string error;
    if (!connection.load_history(history, error)) {
        report.status = MigrationRunStatus::SetupFailure;
        report.error = "failed to load migration history: " + error;
        return report;
    }

    std::vector<MigrationFile> files;
    if (!discover_migration_files(directory, files, error)) {
        report.status = MigrationRunStatus::SetupFailure;
        report.error = error;
        return report;
    }

    // Pre-validate EVERY applied version against its local file before any
    // skip/apply action: a tampered file must fail the run closed with
    // nothing reported as applied or skipped (fail-closed contract, plan
    // N19). History rows without a local file are informational only.
    std::vector<std::uint32_t> verified_versions;
    for (const MigrationHistoryRow& row : history) {
        const auto it = std::find_if(files.begin(), files.end(),
                                     [&](const MigrationFile& file) {
                                         return file.version == row.version;
                                     });
        if (it == files.end()) {
            // Applied version with no local file: informational only; the
            // runner never removes applied history (no destructive SQL).
            continue;
        }
        std::string checksum;
        std::string hash_error;
        if (!sha256_file_hex(it->path, checksum, hash_error)) {
            report.status = MigrationRunStatus::SetupFailure;
            report.error = hash_error;
            return report;
        }
        if (row.checksum_hex != checksum) {
            report.status = MigrationRunStatus::ChecksumMismatch;
            report.error =
                "migration V" + std::to_string(row.version) + " (" + row.name +
                ") checksum mismatch: history " + row.checksum_hex +
                ", file " + checksum +
                "; the migration file was edited after it was applied; refusing "
                "to proceed (fail closed)";
            return report;
        }
        verified_versions.push_back(row.version);
    }
    report.skipped_versions = verified_versions;

    for (const MigrationFile& file : files) {
        if (std::find(report.skipped_versions.begin(),
                      report.skipped_versions.end(),
                      file.version) != report.skipped_versions.end()) {
            continue;
        }
        std::ifstream stream(file.path, std::ios::binary);
        if (!stream) {
            report.status = MigrationRunStatus::SetupFailure;
            report.error = "cannot read migration file: " + file.path;
            return report;
        }
        const std::string content((std::istreambuf_iterator<char>(stream)),
                                  std::istreambuf_iterator<char>());
        const auto statements = split_sql_statements(content);
        if (statements.empty()) {
            report.status = MigrationRunStatus::SetupFailure;
            report.error = "migration file contains no statements: " + file.path;
            return report;
        }
        std::string checksum;
        std::string hash_error;
        if (!sha256_file_hex(file.path, checksum, hash_error)) {
            report.status = MigrationRunStatus::SetupFailure;
            report.error = hash_error;
            return report;
        }
        for (std::size_t i = 0; i < statements.size(); ++i) {
            std::string failure;
            if (!connection.execute(statements[i], failure)) {
                report.status = MigrationRunStatus::StatementFailure;
                report.failure.version = file.version;
                report.failure.statement_index = i;
                report.failure.sql = statements[i];
                report.failure.message = failure;
                report.error = "migration V" + std::to_string(file.version) +
                               " statement " + std::to_string(i) + " failed: " +
                               failure;
                return report;
            }
        }
        if (!connection.record_applied(file.version, file.name, checksum,
                                       error)) {
            report.status = MigrationRunStatus::SetupFailure;
            report.error =
                "failed to record applied migration V" +
                std::to_string(file.version) + ": " + error;
            return report;
        }
        report.applied_versions.push_back(file.version);
    }

    report.status = MigrationRunStatus::Success;
    (void)tool_id; // Tool ID is recorded via record_applied implementations.
    return report;
}

} // namespace kepler::db
