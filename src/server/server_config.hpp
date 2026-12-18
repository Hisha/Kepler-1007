#pragma once

// K1007-005 Phase 2: typed server configuration (approved plan §3,
// assignment R-005-02/03; recipe configuration/typed-configuration.md).
//
// A RuntimeConfig Schema is loaded from defaults, an optional config file,
// and `--set KEY=VALUE` command-line overrides, then validated with
// per-field constraints and one cross-field rule (database identity). All
// failures are rejected BEFORE any module registration or I/O (exit 2).
//
// The database password is never a configuration key. Only the NAME of the
// environment variable holding it is configured
// (database.credential_environment, default KEPLER_DB_PASSWORD); the value
// is loaded at connect time through the SDK ICredentialSource/SecretValue
// contract (src/db/db_config.hpp EnvironmentCredentialSource). Diagnostics
// name variables, never values.
//
// Keys (the StandaloneRuntime adds its own step-wait/shutdown-timeout keys;
// they are not defined here):
//   database.host                    string  default 127.0.0.1
//   database.port                    uint    default 3306, 1..65535
//   database.name                    string  REQUIRED, must equal
//                                            kepler1007 (cross-validator)
//   database.user                    string  REQUIRED, 1..64 bytes
//   database.ca_file                 string  REQUIRED, 1..4096 bytes
//   database.credential_environment  string  default KEPLER_DB_PASSWORD
//   simulation.tick_rate_hz          uint    default 20, 1..1000
//   simulation.bounded_ticks         uint    optional (absent = unbounded),
//                                            >= 1 when present

#include <hisha/runtime/config/Configuration.hpp>

#include <cstdint>
#include <optional>
#include <string>

#include "framework/Result.hpp"

namespace kepler::server {

// Builds the server configuration schema (field specs + cross-validator).
framework::Status build_server_config_schema(
    hisha::runtime::config::Schema& schema) noexcept;

// Extracted, fully validated server settings. All members are present only
// when extraction succeeded (the schema guarantees defaults for everything
// except the required keys).
struct ServerSettings final {
    std::string database_host;
    std::uint16_t database_port{0};
    std::string database_name;
    std::string database_user;
    std::string database_ca_file;
    std::string credential_environment; // variable NAME only
    std::uint32_t tick_rate_hz{20};
    std::optional<std::uint64_t> bounded_ticks; // nullopt = unbounded
    std::uint32_t max_loaded_systems{256};
};

// Extracts validated settings. Returns false with an actionable message
// when a validated value is missing or out of the runtime's accepted range
// (defensive: the schema already constrains these).
bool extract_server_settings(
    const hisha::runtime::config::ValidatedConfiguration& configuration,
    ServerSettings& settings_out, std::string& error_out) noexcept;

} // namespace kepler::server
