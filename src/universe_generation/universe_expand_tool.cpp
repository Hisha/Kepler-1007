#include "catalog/sdk_connection.hpp"
#include "db/db_config.hpp"
#include "universe_generation/universe_apply.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

namespace {

using kepler::universe_generation::Config;

bool parse_u64(std::string_view text, std::uint64_t& out) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
    return result.ec == std::errc() && result.ptr == text.data() + text.size();
}

void usage() {
    std::cout <<
        "usage: kepler1007-universe-expand [options]\n"
        "  --target-system-count N   requested TOTAL systems (default 101; max 1000000)\n"
        "  --batch-size N            transactional systems per batch (default 64; max 4096)\n"
        "  --seed N                  stable unsigned seed\n"
        "  --policy-version TEXT     stable generation policy version\n"
        "  --fault-after-batches N  test-only interruption after N commits\n"
        "  --apply                   connect and expand the local development DB\n"
        "  --help                    show this text\n"
        "Without --apply this command is pure/read-only and prints the identity contract.\n";
}

} // namespace

int main(int argc, char** argv) {
    Config config;
    bool apply = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        auto value_after = [&](std::string_view option) -> std::string_view {
            if (arg.rfind(std::string(option) + "=", 0) == 0)
                return std::string_view(arg).substr(option.size() + 1);
            return {};
        };
        if (arg == "--help" || arg == "-h") {
            usage();
            return 0;
        } else if (arg == "--apply") {
            apply = true;
        } else if (const auto value = value_after("--target-system-count"); !value.empty()) {
            if (!parse_u64(value, config.target_system_count)) {
                std::cerr << "invalid --target-system-count\n";
                return 2;
            }
        } else if (const auto value = value_after("--batch-size"); !value.empty()) {
            std::uint64_t parsed = 0;
            if (!parse_u64(value, parsed) || parsed > SIZE_MAX) {
                std::cerr << "invalid --batch-size\n";
                return 2;
            }
            config.batch_size = static_cast<std::size_t>(parsed);
        } else if (const auto value = value_after("--seed"); !value.empty()) {
            if (!parse_u64(value, config.seed)) {
                std::cerr << "invalid --seed\n";
                return 2;
            }
        } else if (const auto value = value_after("--policy-version"); !value.empty()) {
            config.policy_version = std::string(value);
        } else if (const auto value = value_after("--fault-after-batches"); !value.empty()) {
            std::uint64_t parsed = 0;
            if (!parse_u64(value, parsed) || parsed > SIZE_MAX) {
                std::cerr << "invalid --fault-after-batches\n";
                return 2;
            }
            config.fault_after_batches = static_cast<std::size_t>(parsed);
        } else {
            std::cerr << "unknown option: " << arg << '\n';
            return 2;
        }
    }

    std::string error;
    if (!config.validate(error)) {
        std::cerr << "kepler1007-universe-expand: " << error << '\n';
        return 2;
    }
    std::cout << "target_system_count=" << config.target_system_count
              << " batch_size=" << config.batch_size
              << " seed=" << config.seed
              << " policy_version=" << config.policy_version
              << " config_identity=" << config.identity() << '\n';
    if (!apply) {
        const std::uint64_t first = config.target_system_count > 101 ? 102 : 101;
        const auto sample = kepler::universe_generation::generate_system(first, config);
        std::cout << "mode=preview no_database_access=yes sample_key="
                  << sample.stable_key << " sample_hash="
                  << sample.canonical_hash << '\n';
        return 0;
    }

    const auto names = kepler::db::development_env_names();
    auto options = kepler::db::connection_options_from_env(names, error);
    if (!options || options->database != kepler::db::kDevelopmentDatabaseName ||
        options->host != "127.0.0.1") {
        if (error.empty()) error = "apply requires local database kepler1007 at 127.0.0.1";
        std::cerr << "kepler1007-universe-expand: " << error << '\n';
        return 3;
    }
    kepler::db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connected = factory->connect(*options, hisha::database::DatabaseLimits{}, credentials);
    if (!connected) {
        std::cerr << "kepler1007-universe-expand: database connection failed\n";
        return 4;
    }
    auto connection = std::move(connected).value();
    kepler::catalog::SdkCatalogConnection adapter(*connection);
    kepler::universe_generation::ApplyReport report;
    const bool ok = kepler::universe_generation::apply_expansion(
        adapter, config, report, error);
    connection->close();
    if (!ok) {
        std::cerr << "kepler1007-universe-expand: " << error << '\n';
        return 5;
    }
    std::cout << "status=committed initial_count=" << report.initial_count
              << " final_count=" << report.final_count
              << " batches=" << report.batches_committed
              << " systems_written=" << report.systems_written
              << " peak_batch_systems=" << report.peak_batch_systems
              << " idempotent=" << (report.idempotent ? "yes" : "no")
              << '\n';
    return 0;
}
