// Kepler-1007 negative integration test: deterministic database failure
// paths (K1007-002 Phase B, approved proposal §9 T4).
//
// Verifies database failure handling WITHOUT a running database and WITHOUT
// any environment or filesystem dependency beyond one self-created dummy CA
// file. Every case exercises a local validation/rejection path only — no
// network I/O occurs (DatabaseModule::initialize validates configuration
// only; no connect() is attempted against a configured factory).
//
// All assertions were written from a contract probe recorded against the
// installed HishaFramework 0.2.1-mariadb static library BEFORE this test was
// written (recorded in assignments/K1007-002/assignment-progress.md):
//   - zero-argument connect() on a raw, unconfigured provider factory is
//     rejected with ErrorCode::InvalidState / ErrorClass::Configuration,
//     operation "connect", message "Connection factory is not configured"
//     (Database.hpp contract);
//   - DatabaseModule::initialize() rejects invalid configuration with
//     framework::ErrorCode::InvalidLifecycleOperation, module id "database",
//     and the IConnectionFactory service stays unpublished (no connection
//     produced). Observed validation messages:
//       * invalid endpoint fields or port 0:
//         "Invalid endpoint or session configuration"
//       * null credential source: "Credential source is required"
//       * verified TLS without a CA source:
//         "Verified TLS requires a CA source"
//       * unreadable CA file path: "Configured CA file is not readable"
//     A readable dummy CA file satisfies the readability check, so these
//     cases are independent of the real CA path.
//   - a fully valid configuration initializes successfully and publishes
//     the factory (control case);
//   - compiled/runtime connector versions are reported and must satisfy
//     compiled >= minimum ("3.4.11") with runtime == compiled.
//
// Exit 0 only if all assertions hold; otherwise a diagnostic is printed to
// stderr. No assert is used, so the checks remain active in Release.

#include <framework/Host.hpp>
#include <hisha/database/Database.hpp>
#include <hisha/database/host/DatabaseModule.hpp>
#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& description) {
    if (!condition) {
        std::cerr << "kepler1007 negative database test FAIL: " << description
                  << '\n';
        ++failures;
    }
}

// Credential source whose load() always fails. It is never invoked by these
// cases; only its presence (or absence) in the module config is tested.
class FailingCredentialSource final : public hisha::database::ICredentialSource {
public:
    hisha::database::Result<hisha::database::SecretValue> load(
        std::string_view) noexcept override {
        hisha::database::Error error;
        error.code = hisha::database::ErrorCode::InvalidConfiguration;
        error.classification = hisha::database::ErrorClass::Configuration;
        error.operation.assign("load_credentials");
        error.safe_message.assign("negative test credential source: no credentials");
        return hisha::database::Result<hisha::database::SecretValue>::failure(
            std::move(error));
    }
};

// Best-effort removal of the self-created dummy CA file at scope exit.
class TempFileGuard final {
public:
    explicit TempFileGuard(std::filesystem::path path)
        : path_(std::move(path)) {}
    TempFileGuard(const TempFileGuard&) = delete;
    TempFileGuard& operator=(const TempFileGuard&) = delete;
    ~TempFileGuard() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

// Base configuration with valid endpoint fields; the CA file is supplied by
// the caller (dummy path for the control, cleared/unreadable for CA cases).
hisha::database::ConnectionOptions base_options() {
    hisha::database::ConnectionOptions options;
    options.host = "127.0.0.1";
    options.port = 3306;
    options.database = "kepler1007_negative_test";
    options.user = "negative_test_user";
    options.credential_reference = "KEPLER_DB_PASSWORD";
    options.tls.mode = hisha::database::TlsMode::VerifyIdentity;
    return options;
}

hisha::database::host::DatabaseModuleConfig make_config(
    hisha::database::ConnectionOptions options, bool with_credentials = true) {
    hisha::database::host::DatabaseModuleConfig config;
    config.connection = std::move(options);
    config.limits = hisha::database::DatabaseLimits{};
    if (with_credentials) {
        config.credentials = std::make_shared<FailingCredentialSource>();
    }
    return config;
}

// Invalid-configuration case: registration must succeed (validation happens
// at initialize), initialize must fail with the probed contract, no factory
// may be published (no connection produced), and shutdown must succeed.
void run_invalid_case(const char* label,
                      hisha::database::host::DatabaseModuleConfig config,
                      std::string_view expected_message_fragment) {
    framework::Host host;
    const auto registered = host.register_module(std::make_unique<
        hisha::database::host::DatabaseModule>(std::move(config),
                                               hisha::database::mariadb::create_factory()));
    check(registered.is_success(),
          std::string(label) + ": module registration succeeds");
    if (registered.is_error()) {
        std::cerr << "kepler1007 negative database test: " << label
                  << ": unexpected registration failure: "
                  << registered.error().message << '\n';
        return;
    }

    const auto init = host.initialize_modules();
    check(init.is_error(),
          std::string(label) + ": initialize_modules reports failure");
    if (init.is_error()) {
        const auto& error = init.error();
        check(error.code == framework::ErrorCode::InvalidLifecycleOperation,
              std::string(label) + ": failure code is InvalidLifecycleOperation");
        check(error.moduleId.has_value() && *error.moduleId == "database",
              std::string(label) + ": error is attributed to module 'database'");
        check(error.message.find(expected_message_fragment) != std::string::npos,
              std::string(label) + ": validation message identifies the invalid field");
    }
    check(host.services().get_service<hisha::database::IConnectionFactory>() == nullptr,
          std::string(label) + ": no connection factory published (no connection produced)");

    const auto shutdown = host.shutdown();
    check(shutdown.is_success(), std::string(label) + ": shutdown succeeds");
}

// Control case: a fully valid configuration must initialize and publish the
// factory (validation-only; start/connect are never called, so no network
// I/O occurs).
void run_control_case(const char* label,
                      hisha::database::host::DatabaseModuleConfig config) {
    framework::Host host;
    const auto registered = host.register_module(std::make_unique<
        hisha::database::host::DatabaseModule>(std::move(config),
                                               hisha::database::mariadb::create_factory()));
    check(registered.is_success(),
          std::string(label) + ": module registration succeeds");
    if (registered.is_error()) {
        std::cerr << "kepler1007 negative database test: " << label
                  << ": unexpected registration failure: "
                  << registered.error().message << '\n';
        return;
    }

    const auto init = host.initialize_modules();
    check(init.is_success(), std::string(label) + ": valid config initializes");
    check(host.services().get_service<hisha::database::IConnectionFactory>() != nullptr,
          std::string(label) + ": connection factory service published");

    const auto shutdown = host.shutdown();
    check(shutdown.is_success(), std::string(label) + ": shutdown succeeds");
}

// Dotted-decimal version component parse (bounded, exception-free).
std::vector<unsigned> parse_version(std::string_view text) {
    std::vector<unsigned> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t dot = text.find('.', start);
        const std::string_view part =
            text.substr(start, dot == std::string_view::npos ? std::string_view::npos
                                                             : dot - start);
        unsigned value = 0;
        bool valid = !part.empty();
        for (const char c : part) {
            if (c < '0' || c > '9') {
                valid = false;
                break;
            }
            value = value * 10U + static_cast<unsigned>(c - '0');
        }
        if (valid) {
            parts.push_back(value);
        }
        if (dot == std::string_view::npos) {
            break;
        }
        start = dot + 1;
    }
    return parts;
}

bool version_at_least(std::string_view value, std::string_view minimum) {
    const auto left = parse_version(value);
    const auto right = parse_version(minimum);
    for (std::size_t i = 0; i < right.size(); ++i) {
        const unsigned l = i < left.size() ? left[i] : 0U;
        if (l != right[i]) {
            return l > right[i];
        }
    }
    return true;
}

} // namespace

int main() {
    // (a) Zero-argument connect() on a raw, unconfigured provider factory:
    //     rejected per the Database.hpp IConnectionFactory contract.
    {
        auto factory = hisha::database::mariadb::create_factory();
        check(factory != nullptr, "create_factory returns a provider factory");
        if (factory) {
            const auto connected = factory->connect();
            check(!connected.has_value(),
                  "zero-argument connect() is rejected on an unconfigured factory");
            if (!connected.has_value()) {
                const auto& error = connected.error();
                check(error.code == hisha::database::ErrorCode::InvalidState,
                      "unconfigured connect() rejected with InvalidState");
                check(error.classification == hisha::database::ErrorClass::Configuration,
                      "unconfigured connect() failure is Configuration-classified");
                check(error.operation == "connect",
                      "unconfigured connect() failure names operation 'connect'");
                check(error.safe_message == "Connection factory is not configured",
                      "unconfigured connect() carries the documented message");
            }
        }
    }

    // (c) Provider version contract (proves linkage resolves to a compliant
    //     connector; deterministic because linkage is fixed at build time).
    {
        const std::string_view compiled =
            hisha::database::mariadb::compiled_connector_version();
        const std::string_view runtime =
            hisha::database::mariadb::runtime_connector_version();
        const std::string_view minimum =
            hisha::database::mariadb::minimum_connector_version;
        check(!compiled.empty(), "compiled connector version is reported");
        check(version_at_least(compiled, minimum),
              "compiled connector version >= required minimum");
        check(runtime == compiled, "runtime connector version matches compiled version");
    }

    // Self-created dummy CA file: initialize() validation checks CA file
    // readability only (probed), so the negative cases below are independent
    // of the real CA path and of any environment.
    const std::filesystem::path ca_path =
        std::filesystem::temp_directory_path() / "kepler1007-t4-dummy-ca.pem";
    {
        std::ofstream out(ca_path, std::ios::trunc);
        out << "-----BEGIN CERTIFICATE-----\n"
            << "Kepler-1007 negative test placeholder; validation checks "
               "readability only.\n"
            << "-----END CERTIFICATE-----\n";
    }
    TempFileGuard ca_guard(ca_path);
    if (!std::filesystem::is_regular_file(ca_path)) {
        std::cerr << "kepler1007 negative database test: cannot create dummy CA "
                  << "file: " << ca_path << '\n';
        return EXIT_FAILURE;
    }

    // (b) Invalid-configuration validation cases (local validation only;
    //     expected messages and error contract observed by probe).
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        options.host.clear();
        run_invalid_case("empty-host", make_config(std::move(options)),
                         "Invalid endpoint or session configuration");
    }
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        options.database.clear();
        run_invalid_case("empty-database", make_config(std::move(options)),
                         "Invalid endpoint or session configuration");
    }
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        options.user.clear();
        run_invalid_case("empty-user", make_config(std::move(options)),
                         "Invalid endpoint or session configuration");
    }
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        options.credential_reference.clear();
        run_invalid_case("empty-credential-reference",
                         make_config(std::move(options)),
                         "Invalid endpoint or session configuration");
    }
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        options.port = 0;
        run_invalid_case("port-zero", make_config(std::move(options)),
                         "Invalid endpoint or session configuration");
    }
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        run_invalid_case("null-credentials", make_config(std::move(options), false),
                         "Credential source is required");
    }
    {
        auto options = base_options(); // VerifyIdentity, no ca_file set
        run_invalid_case("verify-identity-without-ca",
                         make_config(std::move(options)),
                         "Verified TLS requires a CA source");
    }
    {
        auto options = base_options();
        options.tls.mode = hisha::database::TlsMode::VerifyCa; // no ca_file set
        run_invalid_case("verify-ca-without-ca", make_config(std::move(options)),
                         "Verified TLS requires a CA source");
    }
    {
        auto options = base_options();
        options.tls.ca_file =
            ca_path.parent_path() / "kepler1007-t4-nonexistent-ca.pem";
        run_invalid_case("unreadable-ca-file", make_config(std::move(options)),
                         "Configured CA file is not readable");
    }

    // Control: fully valid configuration (dummy readable CA) initializes and
    // publishes the factory. Proves the negative cases fail for the intended
    // reasons, not for a broken fixture.
    {
        auto options = base_options();
        options.tls.ca_file = ca_path;
        run_control_case("control-valid-config", make_config(std::move(options)));
    }

    if (failures != 0) {
        std::cerr << "kepler1007 negative database test: " << failures
                  << " check(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "Kepler-1007: negative database configuration test verified"
              << " (validation failures, unconfigured-factory rejection, and"
              << " provider version contract checked without any database)\n";
    return EXIT_SUCCESS;
}
