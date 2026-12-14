#pragma once

// K1007-003 Phase B: database environment configuration (approved plan §3.1,
// owner dev-DB correction 2026-12-14).
//
// Parses KEPLER_DB_* environment configuration. Per the owner correction,
// `kepler1007` IS the development database: there is no separate test
// database, test account, or KEPLER_TEST_DB_* configuration (former
// decisions D9/C2 are void). Both the migration apply vehicle and the
// opt-in live integration test consume KEPLER_DB_* and target kepler1007
// exclusively. Only variable NAMES are ever inspected or reported; values
// flow into the SDK ICredentialSource/SecretValue contract and are never
// printed, logged, or copied (K1007-002 pattern). Error reporting names
// variables, never values. No hardcoded SDK or credential paths exist here.

#include <hisha/database/Database.hpp>

#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::db {

struct EnvVarNames {
    std::string host;
    std::string port;
    std::string name;
    std::string user;
    std::string password;
    std::string ca_file;

    std::vector<std::string_view> all() const {
        return {host, port, name, user, password, ca_file};
    }
};

// Connection configuration for the development database `kepler1007`
// (kepler1007-schema-migrate apply vehicle and the opt-in live integration
// test; applying is owner-gated, not code-gated).
inline EnvVarNames development_env_names() {
    return {"KEPLER_DB_HOST", "KEPLER_DB_PORT", "KEPLER_DB_NAME",
            "KEPLER_DB_USER", "KEPLER_DB_PASSWORD", "KEPLER_DB_CA_FILE"};
}

// The development database the live integration test must target
// EXCLUSIVELY (owner correction 2026-12-14: `kepler1007` IS the dev
// database; any other configured name is refused before any I/O).
inline constexpr std::string_view kDevelopmentDatabaseName = "kepler1007";

// Collects the names of required variables that are unset or empty
// (names only — values are never inspected beyond presence here).
inline std::vector<std::string> missing_required_env(const EnvVarNames& names) {
    std::vector<std::string> missing;
    for (const std::string_view name : names.all()) {
        const char* value = std::getenv(std::string(name).c_str());
        if (value == nullptr || *value == '\0') {
            missing.emplace_back(name);
        }
    }
    return missing;
}

inline std::string env_value_or_empty(const EnvVarNames& names,
                                      std::string_view which) {
    const char* value = nullptr;
    if (which == names.host) {
        value = std::getenv(names.host.c_str());
    } else if (which == names.port) {
        value = std::getenv(names.port.c_str());
    } else if (which == names.name) {
        value = std::getenv(names.name.c_str());
    } else if (which == names.user) {
        value = std::getenv(names.user.c_str());
    } else if (which == names.ca_file) {
        value = std::getenv(names.ca_file.c_str());
    }
    return value == nullptr ? std::string() : std::string(value);
}

// Exception-free decimal port parse with range validation
// (K1007-002 db_connect.cpp pattern).
inline bool parse_env_port(const std::string& text, std::uint16_t& out) {
    if (text.empty() || text.size() > 5) {
        return false;
    }
    unsigned long value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<unsigned>(c - '0');
        if (value > 65535UL) {
            return false;
        }
    }
    if (value == 0UL) {
        return false;
    }
    out = static_cast<std::uint16_t>(value);
    return true;
}

// Injects the password from its environment variable through the SDK
// credential contract. The value never leaves SecretValue until zeroized.
class EnvironmentCredentialSource final : public hisha::database::ICredentialSource {
public:
    explicit EnvironmentCredentialSource(std::string env_name)
        : env_name_(std::move(env_name)) {}

    hisha::database::Result<hisha::database::SecretValue> load(
        std::string_view reference) noexcept override {
        if (reference != env_name_) {
            return hisha::database::Result<hisha::database::SecretValue>::failure(
                make_error("Credential reference does not match the configured source"));
        }
        const char* value = std::getenv(env_name_.c_str());
        if (value == nullptr || *value == '\0') {
            return hisha::database::Result<hisha::database::SecretValue>::failure(
                make_error("Credential environment variable is unavailable"));
        }
        return hisha::database::Result<hisha::database::SecretValue>::success(
            hisha::database::SecretValue(std::string(value)));
    }

private:
    static hisha::database::Error make_error(std::string_view message) {
        hisha::database::Error error;
        error.code = hisha::database::ErrorCode::InvalidConfiguration;
        error.classification = hisha::database::ErrorClass::Configuration;
        error.operation.assign("load_credentials");
        error.safe_message.assign(message);
        return error;
    }

    std::string env_name_;
};

// Builds SDK connection options from complete environment configuration.
// On failure, `error_out` contains a variable-name-only diagnostic.
inline std::optional<hisha::database::ConnectionOptions>
connection_options_from_env(const EnvVarNames& names, std::string& error_out) {
    const auto missing = missing_required_env(names);
    if (!missing.empty()) {
        error_out = "missing required environment variable(s):";
        for (const std::string& name : missing) {
            error_out += ' ';
            error_out += name;
        }
        return std::nullopt;
    }
    hisha::database::ConnectionOptions options;
    options.host = env_value_or_empty(names, names.host);
    options.database = env_value_or_empty(names, names.name);
    options.user = env_value_or_empty(names, names.user);
    options.credential_reference = names.password;
    options.tls.mode = hisha::database::TlsMode::VerifyIdentity;
    options.tls.ca_file = std::filesystem::path(env_value_or_empty(names, names.ca_file));
    options.connect_timeout = std::chrono::seconds(5);
    options.read_timeout = std::chrono::seconds(10);
    options.write_timeout = std::chrono::seconds(10);
    if (!parse_env_port(env_value_or_empty(names, names.port), options.port)) {
        error_out = names.port + " is not a valid TCP port";
        return std::nullopt;
    }
    return options;
}

} // namespace kepler::db
