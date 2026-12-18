#include "catalog/sdk_connection.hpp"
#include "db/db_config.hpp"
#include "universe_generation/population_apply.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

namespace {

bool parse_u64(std::string_view text, std::uint64_t& value) {
    if (text.empty()) return false;
    const auto parsed =
        std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

bool parse_double(std::string_view text, double& value) {
    if (text.empty()) return false;
    const auto parsed =
        std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

void usage() {
    std::cout
        << "usage: kepler1007-synthetic-populate [options]\n"
        << "  --target-system-count N   total v2 completion target (default: V010 target)\n"
        << "  --batch-size N            systems per approved transaction (default 64; max 4096)\n"
        << "  --seed N                  deterministic population seed\n"
        << "  --policy-version TEXT     versioned scientific policy identity\n"
        << "  --binary-fraction X       procedural binary probability [0,1]\n"
        << "  --apply                   apply one batch to local kepler1007\n"
        << "  --approved-batch SHA256   required with --apply; hash from fresh preview\n"
        << "  --fault-after-commits N   test-only interruption after N committed batches\n"
        << "  --help                    show this help\n"
        << "Default mode connects read-only to validate and preview; no DB writes.\n";
}

} // namespace

int main(int argc, char** argv) {
    using kepler::universe_generation::population::ApplyRequest;
    using kepler::universe_generation::population::Config;

    ApplyRequest request;
    bool apply = false;
    std::uint64_t batch_size = request.batch_size;
    for (int i = 1; i < argc; ++i) {
        const std::string argument(argv[i]);
        const auto value_after = [&](std::string_view option) {
            if (argument.rfind(std::string(option) + "=", 0) == 0) {
                return std::string_view(argument).substr(option.size() + 1);
            }
            return std::string_view{};
        };
        if (argument == "--help" || argument == "-h") {
            usage();
            return 0;
        }
        if (argument == "--apply") {
            apply = true;
            request.apply_authorized = true;
            continue;
        }
        if (const auto value = value_after("--target-system-count");
            !value.empty()) {
            if (!parse_u64(value, request.target_system_count)) {
                std::cerr << "invalid --target-system-count\n";
                return 2;
            }
            continue;
        }
        if (const auto value = value_after("--batch-size"); !value.empty()) {
            if (!parse_u64(value, batch_size) || batch_size > SIZE_MAX) {
                std::cerr << "invalid --batch-size\n";
                return 2;
            }
            continue;
        }
        if (const auto value = value_after("--seed"); !value.empty()) {
            if (!parse_u64(value, request.policy.seed)) {
                std::cerr << "invalid --seed\n";
                return 2;
            }
            continue;
        }
        if (const auto value = value_after("--policy-version");
            !value.empty()) {
            request.policy.policy_version = std::string(value);
            continue;
        }
        if (const auto value = value_after("--binary-fraction");
            !value.empty()) {
            if (!parse_double(value, request.policy.binary_fraction)) {
                std::cerr << "invalid --binary-fraction\n";
                return 2;
            }
            continue;
        }
        if (const auto value = value_after("--approved-batch");
            !value.empty()) {
            request.approved_batch_hash = std::string(value);
            continue;
        }
        if (const auto value = value_after("--fault-after-commits");
            !value.empty()) {
            std::uint64_t parsed = 0;
            if (!parse_u64(value, parsed) || parsed > SIZE_MAX) {
                std::cerr << "invalid --fault-after-commits\n";
                return 2;
            }
            request.fault_after_commits = static_cast<std::size_t>(parsed);
            continue;
        }
        std::cerr << "unknown option: " << argument << '\n';
        return 2;
    }
    request.batch_size = static_cast<std::size_t>(batch_size);
    if (apply && request.approved_batch_hash.empty()) {
        std::cerr << "--apply requires --approved-batch from a fresh preview\n";
        return 2;
    }
    if (!apply && !request.approved_batch_hash.empty()) {
        std::cerr << "--approved-batch is valid only with --apply\n";
        return 2;
    }
    if (request.fault_after_commits > 1) {
        std::cerr << "single-batch command accepts fault injection only at 1\n";
        return 2;
    }
    std::string error;
    if (!request.policy.validate(error) || request.batch_size < 1 ||
        request.batch_size > 4096 ||
        request.target_system_count > 1'000'000) {
        if (error.empty())
            error = "target_system_count or batch_size is outside its allowed range";
        std::cerr << "kepler1007-synthetic-populate: " << error << '\n';
        return 2;
    }

    const auto names = kepler::db::development_env_names();
    auto options =
        kepler::db::connection_options_from_env(names, error);
    if (!options ||
        options->database != kepler::db::kDevelopmentDatabaseName ||
        options->host != "127.0.0.1") {
        if (error.empty())
            error = "preview/apply requires local database kepler1007 at 127.0.0.1";
        std::cerr << "kepler1007-synthetic-populate: " << error << '\n';
        return 3;
    }
    kepler::db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connected =
        factory->connect(*options, hisha::database::DatabaseLimits{}, credentials);
    if (!connected) {
        std::cerr << "kepler1007-synthetic-populate: database connection failed\n";
        return 4;
    }
    auto connection = std::move(connected).value();
    kepler::catalog::SdkCatalogConnection adapter(*connection);
    const auto report =
        kepler::universe_generation::population::apply_population(adapter,
                                                                   request);
    connection->close();
    if (!report.error.empty()) {
        std::cerr << "kepler1007-synthetic-populate: " << report.error << '\n';
        return 5;
    }
    if (report.idempotent) {
        std::cout << "status=complete idempotent=yes completed_through="
                  << report.completed_through
                  << " requested_target=" << report.requested_target
                  << " config_identity=" << report.config_identity << '\n';
        return 0;
    }
    std::cout << "mode=" << (apply ? "apply" : "preview")
              << " config_identity=" << report.config_identity
              << " first_ordinal=" << report.first_ordinal
              << " last_ordinal=" << report.last_ordinal
              << " requested_target=" << report.requested_target
              << " systems_evaluated=" << report.systems_evaluated
              << " batch_hash=" << report.batch_hash << '\n';
    if (!report.committed) {
        std::cout << "status=preview read_only=yes\n";
        return 0;
    }
    std::cout << "status=committed completed_through="
              << report.completed_through
              << " bodies_created=" << report.bodies_created
              << " orbits_created=" << report.orbits_created
              << " batches_committed=" << report.batches_committed
              << " peak_batch_systems=" << report.peak_batch_systems << '\n';
    return 0;
}
