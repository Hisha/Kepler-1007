// Kepler-1007 database connectivity check (K1007-002 Phase B).
//
// Minimal Host-configured database integration per the approved Phase A
// proposal (recipe host-configured-connection.md, example
// database-minimal-connect):
//   - DatabaseModule + zero-argument connect() (the Host-adapter path);
//   - configuration read ONLY from environment variables (existing
//     KEPLER_DB_* names confirmed by owner decision D2); the password is
//     injected through an ICredentialSource and wrapped in SecretValue and
//     is never printed, logged, or committed;
//   - TlsMode::VerifyIdentity with the CA file from KEPLER_DB_CA_FILE
//     (selected after read-only inspection of the live server's enforced
//     TLS; owner decision D3);
//   - readiness is proven by real read-only queries: SELECT DATABASE()
//     must return the configured database name (exactly one row) and
//     SHOW SESSION STATUS LIKE 'Ssl_cipher' must report a non-empty cipher
//     (recipe readiness evidence). DatabaseModule::start() alone is NEVER
//     reported as connectivity.
//   - statements/results/connection are released BEFORE host.shutdown(),
//     and shutdown status is reported (clean-disconnect evidence).
//
// This executable is the read-only acceptance vehicle for the opt-in live
// test; it never runs as part of the default CTest suite. If any required
// environment variable is missing it refuses to run (non-zero exit) BEFORE
// any network I/O. No assert is used, so checks remain active in Release.

#include <framework/Host.hpp>
#include <hisha/database/Database.hpp>
#include <hisha/database/host/DatabaseModule.hpp>
#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using hisha::database::Error;
using hisha::database::IConnection;
using hisha::database::IConnectionFactory;
using hisha::database::ICredentialSource;
using hisha::database::IResult;
using hisha::database::IStatement;
using hisha::database::Result;
using hisha::database::SecretValue;
using hisha::database::TlsMode;

// Environment variable names (existing KEPLER_DB_* configuration, D2).
constexpr std::string_view kEnvHost = "KEPLER_DB_HOST";
constexpr std::string_view kEnvPort = "KEPLER_DB_PORT";
constexpr std::string_view kEnvName = "KEPLER_DB_NAME";
constexpr std::string_view kEnvUser = "KEPLER_DB_USER";
constexpr std::string_view kEnvPassword = "KEPLER_DB_PASSWORD";
constexpr std::string_view kEnvCaFile = "KEPLER_DB_CA_FILE";

// Injects the password from the environment through the SDK credential
// contract. The value never leaves SecretValue until zeroized.
class EnvironmentCredentialSource final : public ICredentialSource {
public:
    explicit EnvironmentCredentialSource(std::string env_name)
        : env_name_(std::move(env_name)) {}

    Result<SecretValue> load(std::string_view reference) noexcept override {
        if (reference != env_name_) {
            return Result<SecretValue>::failure(make_error(
                "Credential reference does not match the configured source"));
        }
        const char* value = std::getenv(env_name_.c_str());
        if (value == nullptr || *value == '\0') {
            return Result<SecretValue>::failure(make_error(
                "Credential environment variable is unavailable"));
        }
        return Result<SecretValue>::success(SecretValue(std::string(value)));
    }

private:
    static Error make_error(std::string_view message) {
        Error error;
        error.code = hisha::database::ErrorCode::InvalidConfiguration;
        error.classification = hisha::database::ErrorClass::Configuration;
        error.operation.assign("load_credentials");
        error.safe_message.assign(message);
        return error;
    }

    std::string env_name_;
};

// Collects the names of all required environment variables that are unset
// or empty (names only — values are never inspected beyond presence here).
std::vector<std::string> missing_required_env() {
    std::vector<std::string> missing;
    const std::string_view required[] = {
        kEnvHost, kEnvPort, kEnvName, kEnvUser, kEnvPassword, kEnvCaFile};
    for (const std::string_view name : required) {
        const char* value = std::getenv(std::string(name).c_str());
        if (value == nullptr || *value == '\0') {
            missing.emplace_back(name);
        }
    }
    return missing;
}

std::string env_value(std::string_view name) {
    return std::string(std::getenv(std::string(name).c_str()));
}

// Exception-free decimal port parse with range validation.
bool parse_port(const std::string& text, std::uint16_t& out) {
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

void print_database_error(const std::string& context, const Error& error) {
    // safe_message and operation are SDK-designed safe diagnostics; they
    // never contain credentials or connection strings.
    std::cerr << "kepler1007-db-connect: " << context << ": operation="
              << error.operation << " code=" << static_cast<int>(error.code)
              << " message=" << error.safe_message << '\n';
}

struct SessionReport {
    std::string database_name;
    std::string tls_cipher;
};

std::unique_ptr<IStatement> prepare_statement(IConnection& connection,
                                              std::string_view sql) {
    auto prepared = connection.prepare(sql);
    if (!prepared) {
        print_database_error("prepare failed", prepared.error());
        return nullptr;
    }
    return std::move(prepared).value();
}

std::unique_ptr<IResult> run_query(IConnection& connection, std::string_view sql) {
    auto statement = prepare_statement(connection, sql);
    if (!statement) {
        return nullptr;
    }
    auto queried = statement->query({});
    if (!queried) {
        print_database_error("query failed", queried.error());
        return nullptr;
    }
    return std::move(queried).value();
}

bool read_text_cell(const IResult& result, std::size_t column,
                    std::string_view label, std::string& out) {
    auto cell = result.cell(column);
    if (!cell) {
        print_database_error(std::string("reading ") + std::string(label) +
                                 " failed",
                             cell.error());
        return false;
    }
    if (!std::holds_alternative<std::string>(cell.value())) {
        std::cerr << "kepler1007-db-connect: unexpected cell type for "
                  << label << '\n';
        return false;
    }
    out = std::get<std::string>(cell.value());
    return true;
}

// Read-only readiness evidence per the installed recipe: the session
// database must match the configured name exactly (one row), and the
// negotiated TLS cipher must be reported non-empty.
bool verify_session(IConnection& connection, std::string_view expected_database,
                    SessionReport& report) {
    auto database_result = run_query(connection, "SELECT DATABASE()");
    if (!database_result) {
        return false;
    }
    auto next = database_result->next();
    if (!next || !next.value()) {
        std::cerr << "kepler1007-db-connect: SELECT DATABASE() returned no row\n";
        return false;
    }
    if (!read_text_cell(*database_result, 0, "DATABASE()", report.database_name)) {
        return false;
    }
    auto no_more = database_result->next();
    if (!no_more || no_more.value()) {
        std::cerr << "kepler1007-db-connect: SELECT DATABASE() returned extra rows\n";
        return false;
    }
    // database_result (and its statement) go out of scope here: statements
    // and results are released before the connection is released.

    auto tls_result = run_query(connection, "SHOW SESSION STATUS LIKE 'Ssl_cipher'");
    if (!tls_result) {
        return false;
    }
    next = tls_result->next();
    if (!next || !next.value()) {
        std::cerr << "kepler1007-db-connect: Ssl_cipher status query returned no row\n";
        return false;
    }
    if (!read_text_cell(*tls_result, 1, "Ssl_cipher", report.tls_cipher)) {
        return false;
    }
    no_more = tls_result->next();
    if (!no_more || no_more.value()) {
        std::cerr << "kepler1007-db-connect: Ssl_cipher query returned extra rows\n";
        return false;
    }

    if (report.database_name != expected_database) {
        std::cerr << "kepler1007-db-connect: connected database mismatch: expected '"
                  << expected_database << "' but got '" << report.database_name
                  << "'\n";
        return false;
    }
    if (report.tls_cipher.empty()) {
        std::cerr << "kepler1007-db-connect: TLS cipher was empty; encrypted session "
                     "was not negotiated\n";
        return false;
    }
    return true;
}

// Consumer module that performs the configured zero-argument connect() and
// the read-only verification. The factory pointer is non-owning (owned by
// the DatabaseModule/Host); the connection is independently owned here and
// is explicitly released before Host shutdown (recipe ordering).
class ConsumerModule final : public framework::IModule {
public:
    explicit ConsumerModule(std::string expected_database)
        : expected_database_(std::move(expected_database)) {}

    std::string_view id() const noexcept override { return "consumer"; }
    std::vector<std::string> dependencies() const override {
        return {std::string(hisha::database::host::database_module_id)};
    }

    framework::Status initialize(framework::ModuleContext& context) override {
        factory_ = context.get_service<IConnectionFactory>();
        if (factory_ == nullptr) {
            return framework::Status::failure(
                {framework::ErrorCode::MissingDependency,
                 "IConnectionFactory service is unavailable"});
        }
        return framework::Status::success();
    }

    framework::Status start() override {
        // DatabaseModule::start() is lazy and performs no connectivity.
        // Real readiness is proven by the configured connect() below.
        auto connected = factory_->connect();
        if (!connected) {
            print_database_error("configured connect() failed", connected.error());
            return framework::Status::failure(
                {framework::ErrorCode::InternalFailure,
                 "Configured database connect() failed"});
        }
        connection_ = std::move(connected).value();
        if (!verify_session(*connection_, expected_database_, report_)) {
            return framework::Status::failure(
                {framework::ErrorCode::InternalFailure,
                 "Database session verification failed"});
        }
        return framework::Status::success();
    }

    // Closes and releases the connection. Idempotent; safe to call before
    // Host shutdown (recipe: release the connection before shutdown).
    void release() noexcept {
        if (connection_) {
            connection_->close();
            connection_.reset();
        }
    }

    framework::Status stop() override {
        release();
        return framework::Status::success();
    }

    framework::Status cleanup() override {
        release();
        factory_ = nullptr;
        return framework::Status::success();
    }

    const SessionReport& report() const noexcept { return report_; }

private:
    std::string expected_database_;
    IConnectionFactory* factory_{nullptr}; // non-owning; owned by DatabaseModule/Host
    std::unique_ptr<IConnection> connection_;
    SessionReport report_;
};

} // namespace

int main() {
    // 1. Environment validation FIRST: refuse to run (non-zero exit, before
    //    any network I/O) if any required variable is missing. Only names
    //    are reported, never values.
    const auto missing = missing_required_env();
    if (!missing.empty()) {
        std::cerr << "kepler1007-db-connect: missing required environment "
                     "variable(s):";
        for (const std::string& name : missing) {
            std::cerr << ' ' << name;
        }
        std::cerr << '\n';
        return EXIT_FAILURE;
    }

    // 2. Build connection options from the existing configuration.
    hisha::database::ConnectionOptions options;
    options.host = env_value(kEnvHost);
    options.database = env_value(kEnvName);
    options.user = env_value(kEnvUser);
    options.credential_reference = std::string(kEnvPassword);
    options.tls.mode = TlsMode::VerifyIdentity;
    options.tls.ca_file = std::filesystem::path(env_value(kEnvCaFile));
    options.connect_timeout = std::chrono::seconds(5);
    options.read_timeout = std::chrono::seconds(5);
    options.write_timeout = std::chrono::seconds(5);
    if (!parse_port(env_value(kEnvPort), options.port)) {
        std::cerr << "kepler1007-db-connect: " << kEnvPort
                  << " is not a valid TCP port\n";
        return EXIT_FAILURE;
    }
    const std::string expected_database = options.database;

    hisha::database::host::DatabaseModuleConfig config;
    config.connection = std::move(options);
    config.limits = hisha::database::DatabaseLimits{};
    config.credentials =
        std::make_shared<EnvironmentCredentialSource>(std::string(kEnvPassword));

    // 3. Register the consumer (dependent first so dependency ordering is
    //    visible) and the Host-configured DatabaseModule with the provider
    //    factory.
    framework::Host host;
    auto consumer = std::make_unique<ConsumerModule>(expected_database);
    ConsumerModule* consumer_ptr = consumer.get();
    if (const auto status = host.register_module(std::move(consumer)); !status) {
        std::cerr << "kepler1007-db-connect: register consumer failed: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (const auto status = host.register_module(std::make_unique<
            hisha::database::host::DatabaseModule>(
            std::move(config), hisha::database::mariadb::create_factory()));
        !status) {
        std::cerr << "kepler1007-db-connect: register database module failed: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }

    // 4. Lifecycle: initialize validates configuration and publishes the
    //    factory; start performs the configured connect() and verification.
    if (const auto status = host.initialize_modules(); !status) {
        std::cerr << "kepler1007-db-connect: initialize failed: "
                  << status.error().message << '\n';
        (void)host.shutdown();
        return EXIT_FAILURE;
    }
    if (const auto status = host.start_modules(); !status) {
        std::cerr << "kepler1007-db-connect: start failed: "
                  << status.error().message << '\n';
        (void)host.shutdown();
        return EXIT_FAILURE;
    }

    // 5. Release the connection explicitly BEFORE Host shutdown (recipe
    //    ordering: statements/results were already released inside
    //    verify_session by scope).
    consumer_ptr->release();

    // 6. Clean shutdown, with its status reported as disconnect evidence.
    if (const auto status = host.shutdown(); !status) {
        std::cerr << "kepler1007-db-connect: shutdown failed: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }

    // 7. Success markers only after ALL checks passed (connectivity,
    //    database-name match, TLS cipher present, clean close, clean
    //    shutdown).
    std::cout << "Kepler-1007: database connectivity verified\n";
    std::cout << "database=" << consumer_ptr->report().database_name << '\n';
    std::cout << "tls_cipher_present="
              << (consumer_ptr->report().tls_cipher.empty() ? "no" : "yes")
              << '\n';
    std::cout << "connection_close=ok\n";
    std::cout << "host_shutdown=ok\n";
    return EXIT_SUCCESS;
}
