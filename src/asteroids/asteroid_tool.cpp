#include "asteroids/asteroid_apply.hpp"

#include "catalog/sdk_connection.hpp"
#include "db/db_config.hpp"

#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <algorithm>
#include <charconv>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

namespace {

bool parse_u64(std::string_view input, std::uint64_t& value) {
    if (input.empty()) return false;
    const auto parsed =
        std::from_chars(input.data(), input.data() + input.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == input.data() + input.size();
}

bool token(std::string_view value) {
    return !value.empty() && value.size() <= 64 &&
           std::all_of(value.begin(), value.end(), [](unsigned char ch) {
               return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                      (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' ||
                      ch == '-';
           });
}

void usage() {
    std::cout
        << "usage: kepler1007-asteroids [options]\n"
        << "  --target-system-count N   total systems to evaluate (default: V010 target)\n"
        << "  --batch-size N            systems per transaction (default 64; max 4096)\n"
        << "  --seed N                  deterministic asteroid seed\n"
        << "  --policy-version TEXT     versioned asteroid policy identity\n"
        << "  --apply                   apply one fresh preview batch\n"
        << "  --approved-batch SHA256   required with --apply\n"
        << "  --help                    show this help\n"
        << "Default operation is read-only preview; only --apply writes.\n";
}

} // namespace

int main(int argc, char** argv) {
    using kepler::asteroids::ApplyRequest;
    ApplyRequest request;
    std::uint64_t batch_size = request.batch_size;
    bool apply = false;
    for (int i = 1; i < argc; ++i) {
        const std::string argument(argv[i]);
        const auto value_after = [&](std::string_view option) {
            if (argument.rfind(std::string(option) + "=", 0) == 0)
                return std::string_view(argument).substr(option.size() + 1);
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
            if (!token(value)) {
                std::cerr << "invalid --policy-version token\n";
                return 2;
            }
            request.policy.policy_version = std::string(value);
            continue;
        }
        if (const auto value = value_after("--approved-batch");
            !value.empty()) {
            request.approved_batch_hash = std::string(value);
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
    std::string error;
    if (!request.policy.validate(error) || request.batch_size == 0 ||
        request.batch_size > 4096 ||
        request.target_system_count > 1'000'000) {
        if (error.empty())
            error = "target_system_count or batch_size is outside its allowed range";
        std::cerr << "kepler1007-asteroids: " << error << '\n';
        return 2;
    }

    const auto names = kepler::db::development_env_names();
    auto options = kepler::db::connection_options_from_env(names, error);
    if (!options ||
        options->database != kepler::db::kDevelopmentDatabaseName ||
        options->host != "127.0.0.1") {
        if (error.empty())
            error = "asteroid completion requires local database kepler1007 at 127.0.0.1";
        std::cerr << "kepler1007-asteroids: " << error << '\n';
        return 3;
    }
    kepler::db::EnvironmentCredentialSource credentials(names.password);
    auto factory = hisha::database::mariadb::create_factory();
    auto connected =
        factory->connect(*options, hisha::database::DatabaseLimits{}, credentials);
    if (!connected) {
        std::cerr << "kepler1007-asteroids: database connection failed\n";
        return 4;
    }
    auto connection = std::move(connected).value();
    kepler::catalog::SdkCatalogConnection adapter(*connection);
    const auto report =
        kepler::asteroids::apply_asteroid_batch(adapter, request);
    connection->close();
    if (report.commit_outcome_unknown) {
        request.apply_authorized = false;
        request.approved_batch_hash.clear();
        auto reconciled_connection = factory->connect(
            *options, hisha::database::DatabaseLimits{}, credentials);
        if (!reconciled_connection) {
            std::cerr << "kepler1007-asteroids: commit outcome remains unknown; "
                         "fresh-connection reconciliation failed; no replay "
                         "was attempted\n";
            return 5;
        }
        auto second_connection = std::move(reconciled_connection).value();
        kepler::catalog::SdkCatalogConnection second_adapter(*second_connection);
        const auto reconciliation =
            kepler::asteroids::apply_asteroid_batch(second_adapter, request);
        second_connection->close();
        if (!reconciliation.error.empty()) {
            std::cerr << "kepler1007-asteroids: commit outcome remains unknown; "
                      << reconciliation.error << "; no replay was attempted\n";
            return 5;
        }
        if (reconciliation.idempotent ||
            reconciliation.first_ordinal > report.last_ordinal) {
            std::cout << "status=commit-reconciled committed=yes first_ordinal="
                      << report.first_ordinal << " last_ordinal="
                      << report.last_ordinal << " batch_hash="
                      << report.batch_hash
                      << " source=verified-fresh-connection no_replay=yes\n";
            return 0;
        }
        if (reconciliation.first_ordinal == report.first_ordinal &&
            reconciliation.last_ordinal == report.last_ordinal &&
            reconciliation.batch_hash == report.batch_hash) {
            std::cerr << "kepler1007-asteroids: fresh-connection reconciliation "
                         "found the approved batch is not committed; no replay "
                         "was attempted; run a new preview\n";
            return 5;
        }
        std::cerr << "kepler1007-asteroids: commit outcome remains unknown; "
                     "fresh-connection state does not match the attempted "
                     "batch; no replay was attempted\n";
        return 5;
    }
    if (!report.error.empty()) {
        std::cerr << "kepler1007-asteroids: " << report.error << '\n';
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
              << " source_identity=" << report.source_identity
              << " first_ordinal=" << report.first_ordinal
              << " last_ordinal=" << report.last_ordinal
              << " requested_target=" << report.requested_target
              << " systems_evaluated=" << report.systems_evaluated
              << " fields=" << report.fields_created
              << " pockets=" << report.pockets_created
              << " nodes=" << report.nodes_created
              << " zero_or_deferred=" << report.zero_or_deferred
              << " batch_hash=" << report.batch_hash << '\n';
    if (!report.committed) {
        std::cout << "status=preview read_only=yes\n";
        return 0;
    }
    std::cout << "status=committed completed_through="
              << report.completed_through
              << " systems=" << report.systems_evaluated
              << " fields=" << report.fields_created
              << " nodes=" << report.nodes_created << '\n';
    return 0;
}
