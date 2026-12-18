// K1007-005 Phase 2: typed server configuration implementation.
// See server_config.hpp for the key contracts.

#include "server/server_config.hpp"

#include "db/db_config.hpp" // kDevelopmentDatabaseName (single source of truth)
#include "sim/fixed_step_runtime.hpp" // tick-rate bounds and default

#include <utility>

namespace kepler::server {
namespace {

using hisha::runtime::config::FieldSpec;
using hisha::runtime::config::ValidationIssue;
using hisha::runtime::config::Value;
using hisha::runtime::config::ValueType;

framework::Status add_field(hisha::runtime::config::Schema& schema,
                            FieldSpec field) {
    if (auto status = schema.add(std::move(field)); !status) {
        return framework::Status::failure(
            {framework::ErrorCode::InternalFailure,
             "server configuration schema rejected a field specification"});
    }
    return framework::Status::success();
}

} // namespace

framework::Status build_server_config_schema(
    hisha::runtime::config::Schema& schema) noexcept {
    {
        FieldSpec host;
        host.key = "database.host";
        host.type = ValueType::String;
        host.default_value = Value{std::string{"127.0.0.1"}};
        host.string.min_bytes = 1;
        host.string.max_bytes = 255;
        host.constraint_label = "database.host must be 1-255 bytes";
        if (auto status = add_field(schema, std::move(host)); !status) return status;
    }
    {
        FieldSpec port;
        port.key = "database.port";
        port.type = ValueType::UInt64;
        port.default_value = Value{std::uint64_t{3306}};
        port.numeric.unsigned_min = 1;
        port.numeric.unsigned_max = 65535;
        port.constraint_label = "database.port must be between 1 and 65535";
        if (auto status = add_field(schema, std::move(port)); !status) return status;
    }
    {
        FieldSpec name;
        name.key = "database.name";
        name.type = ValueType::String;
        name.required = true;
        name.string.min_bytes = 1;
        name.string.max_bytes = 64;
        name.constraint_label = "database.name must be 1-64 bytes";
        if (auto status = add_field(schema, std::move(name)); !status) return status;
    }
    {
        FieldSpec user;
        user.key = "database.user";
        user.type = ValueType::String;
        user.required = true;
        user.string.min_bytes = 1;
        user.string.max_bytes = 64;
        user.constraint_label = "database.user must be 1-64 bytes";
        if (auto status = add_field(schema, std::move(user)); !status) return status;
    }
    {
        FieldSpec ca_file;
        ca_file.key = "database.ca_file";
        ca_file.type = ValueType::String;
        ca_file.required = true;
        ca_file.string.min_bytes = 1;
        ca_file.string.max_bytes = 4096;
        ca_file.constraint_label = "database.ca_file must be 1-4096 bytes";
        if (auto status = add_field(schema, std::move(ca_file)); !status) return status;
    }
    {
        FieldSpec credential_environment;
        credential_environment.key = "database.credential_environment";
        credential_environment.type = ValueType::String;
        credential_environment.default_value =
            Value{std::string{"KEPLER_DB_PASSWORD"}};
        credential_environment.string.min_bytes = 1;
        credential_environment.string.max_bytes = 64;
        credential_environment.constraint_label =
            "database.credential_environment must be 1-64 bytes";
        if (auto status = add_field(schema, std::move(credential_environment));
            !status) {
            return status;
        }
    }
    {
        FieldSpec tick_rate;
        tick_rate.key = "simulation.tick_rate_hz";
        tick_rate.type = ValueType::UInt64;
        tick_rate.default_value = Value{std::uint64_t{kepler::sim::kDefaultTickRateHz}};
        tick_rate.numeric.unsigned_min = kepler::sim::kMinTickRateHz;
        tick_rate.numeric.unsigned_max = kepler::sim::kMaxTickRateHz;
        tick_rate.constraint_label =
            "simulation.tick_rate_hz must be between 1 and 1000";
        if (auto status = add_field(schema, std::move(tick_rate)); !status) return status;
    }
    {
        FieldSpec max_loaded;
        max_loaded.key = "universe.max_loaded_systems";
        max_loaded.type = ValueType::UInt64;
        max_loaded.default_value = Value{std::uint64_t{256}};
        max_loaded.numeric.unsigned_min = 1;
        max_loaded.numeric.unsigned_max = 100000;
        max_loaded.constraint_label =
            "universe.max_loaded_systems must be between 1 and 100000";
        if (auto status = add_field(schema, std::move(max_loaded)); !status) {
            return status;
        }
    }
    {
        FieldSpec bounded_ticks;
        bounded_ticks.key = "simulation.bounded_ticks";
        bounded_ticks.type = ValueType::UInt64;
        // Optional: absent means unbounded (run until stopped).
        bounded_ticks.numeric.unsigned_min = 1;
        bounded_ticks.constraint_label = "simulation.bounded_ticks must be >= 1";
        if (auto status = add_field(schema, std::move(bounded_ticks)); !status) {
            return status;
        }
    }

    schema.set_cross_validator(
        [](const hisha::runtime::config::ValidatedConfiguration& configuration) {
            std::vector<ValidationIssue> issues;
            const auto* name = configuration.get_string("database.name");
            if (name != nullptr &&
                *name != kepler::db::kDevelopmentDatabaseName) {
                issues.push_back({{"database.name"},
                                  "database.name must be '" +
                                      std::string(kepler::db::kDevelopmentDatabaseName) +
                                      "' (the authorized development database); "
                                      "the server refuses any other target"});
            }
            return issues;
        });
    return framework::Status::success();
}

bool extract_server_settings(
    const hisha::runtime::config::ValidatedConfiguration& configuration,
    ServerSettings& settings_out, std::string& error_out) noexcept {
    auto require_string = [&](std::string_view key, std::string& out) {
        const auto* value = configuration.get_string(key);
        if (value == nullptr) {
            error_out = std::string("configuration: required key '") +
                        std::string(key) + "' is unavailable";
            return false;
        }
        out = *value;
        return true;
    };
    auto require_uint = [&](std::string_view key, std::uint64_t& out) {
        const auto* value = configuration.get_uint64(key);
        if (value == nullptr) {
            error_out = std::string("configuration: key '") + std::string(key) +
                        "' is unavailable";
            return false;
        }
        out = *value;
        return true;
    };

    ServerSettings settings;
    std::uint64_t port = 0;
    if (!require_string("database.host", settings.database_host) ||
        !require_uint("database.port", port) ||
        !require_string("database.name", settings.database_name) ||
        !require_string("database.user", settings.database_user) ||
        !require_string("database.ca_file", settings.database_ca_file) ||
        !require_string("database.credential_environment",
                        settings.credential_environment)) {
        return false;
    }
    if (port < 1 || port > 65535) {
        error_out = "configuration: database.port is out of range";
        return false;
    }
    settings.database_port = static_cast<std::uint16_t>(port);

    std::uint64_t tick_rate = 0;
    if (!require_uint("simulation.tick_rate_hz", tick_rate) ||
        tick_rate < kepler::sim::kMinTickRateHz ||
        tick_rate > kepler::sim::kMaxTickRateHz) {
        error_out = "configuration: simulation.tick_rate_hz is out of range";
        return false;
    }
    settings.tick_rate_hz = static_cast<std::uint32_t>(tick_rate);

    std::uint64_t max_loaded = 0;
    if (!require_uint("universe.max_loaded_systems", max_loaded) ||
        max_loaded < 1 || max_loaded > 100000) {
        error_out = "configuration: universe.max_loaded_systems is out of range";
        return false;
    }
    settings.max_loaded_systems = static_cast<std::uint32_t>(max_loaded);

    if (const auto* bounded = configuration.get_uint64("simulation.bounded_ticks");
        bounded != nullptr) {
        if (*bounded < 1) {
            error_out = "configuration: simulation.bounded_ticks must be >= 1";
            return false;
        }
        settings.bounded_ticks = *bounded;
    }

    settings_out = settings;
    return true;
}

} // namespace kepler::server
