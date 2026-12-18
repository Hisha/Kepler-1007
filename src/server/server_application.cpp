// K1007-005 Phase 2/4/5: server application and module implementation.
// See server_application.hpp for the architecture contract.
//
// Wiring follows the installed database-minimal-connect and
// persistent-server examples: the factory is acquired as a non-owning
// pointer in initialize(); the connection is opened through the configured
// zero-argument connect() in start() (DatabaseModule::start() is lazy);
// the connection is owned by this module and closed on stop/cleanup.

#include "server/server_application.hpp"

#include <hisha/database/host/DatabaseModule.hpp>
#include <hisha/database/mariadb/MariaDbProvider.hpp>

#include "db/db_config.hpp" // EnvironmentCredentialSource (KEPLER_DB_* contract)
#include "server/db_startup.hpp"
#include "server/sdk_query_source.hpp"
#include "server/universe_loader.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <thread>
#include <utility>

namespace kepler::server {
namespace {

framework::Status fail(std::string message) {
    return framework::Status::failure(
        {framework::ErrorCode::InternalFailure, std::move(message)});
}

} // namespace

KeplerServerModule::KeplerServerModule(ServerSettings settings,
                                       std::unique_ptr<sim::IClock> clock) noexcept
    : settings_(std::move(settings)), clock_(std::move(clock)) {}

KeplerServerModule::~KeplerServerModule() = default;

framework::Status KeplerServerModule::initialize(framework::ModuleContext& context) {
    factory_ = context.get_service<hisha::database::IConnectionFactory>();
    if (factory_ == nullptr) {
        return framework::Status::failure(
            {framework::ErrorCode::MissingDependency,
             "IConnectionFactory service is unavailable (is the database module "
             "registered?)"});
    }
    return framework::Status::success();
}

framework::Status KeplerServerModule::start() {
    if (const auto status = run_startup_pipeline(); !status) {
        return status;
    }
    started_ = true;
    return framework::Status::success();
}

framework::Status KeplerServerModule::run_startup_pipeline() {
    // 1. Connect through the Host-configured factory (credentials are
    //    injected by DatabaseModule from EnvironmentCredentialSource; the
    //    password never appears here or in any diagnostic).
    auto connected = factory_->connect();
    if (!connected) {
        return fail("startup: database connect failed (operation=" +
                    connected.error().operation + "; message=" +
                    connected.error().safe_message + ")");
    }
    connection_ = std::move(connected).value();
    if (connection_ == nullptr) {
        return fail("startup: database connect returned no connection");
    }

    // 2. Read-only startup validation: identity, migrations, catalog.
    SdkQuerySource source(*connection_);
    const auto validation =
        verify_startup_state(source, settings_.database_name);
    if (!validation.success) {
        return fail("startup: " + validation.error);
    }

    // 3. Load the read-only universe (SELECT-only; no writes, R-005-10).
    const auto load = load_universe(
        source, universe_,
        UniverseLoadOptions{static_cast<std::size_t>(settings_.max_loaded_systems)});
    if (!load.success) {
        return fail("startup: " + load.error);
    }

    // 4. Construct the deterministic fixed-step runtime.
    runtime_ = std::make_unique<sim::FixedStepRuntime>(*clock_,
                                                       settings_.tick_rate_hz);
    if (!runtime_->start()) {
        // start() on a fresh runtime only fails for an invalid rate, which
        // configuration already rejected; fail closed regardless.
        return fail("startup: simulation runtime could not start (tick rate " +
                    std::to_string(settings_.tick_rate_hz) + " Hz)");
    }
    if (settings_.bounded_ticks.has_value()) {
        runtime_->set_tick_limit(*settings_.bounded_ticks);
    }

    print_startup_summary();
    return framework::Status::success();
}

framework::Status KeplerServerModule::stop() {
    // A Runtime-observed stop (SIGINT/SIGTERM) may complete shutdown without
    // re-entering run_once; report the tick statistics here so the stop is
    // observable. Guarded: bounded completion already printed via run_once.
    print_final_summary();
    if (runtime_ != nullptr) {
        runtime_->stop();
    }
    return framework::Status::success();
}

framework::Status KeplerServerModule::cleanup() {
    if (runtime_ != nullptr) {
        runtime_->shutdown(); // permanent: no ticks after shutdown (R-005-16)
        runtime_.reset();
    }
    if (connection_ != nullptr) {
        connection_->close();
        connection_.reset();
    }
    factory_ = nullptr;
    cleaned_ = true;
    return framework::Status::success();
}

void KeplerServerModule::print_startup_summary() const {
    const sim::UniverseCounts counts = universe_.counts();
    std::cout << "kepler1007-server: universe loaded (systems="
              << counts.systems << ", bodies=" << counts.bodies
              << ", stars=" << counts.stars << ", planets=" << counts.planets
              << ", orbits=" << counts.orbits
              << ", max_loaded_systems=" << settings_.max_loaded_systems
              << ", tick_rate_hz=" << settings_.tick_rate_hz
              << (settings_.bounded_ticks.has_value()
                      ? ", bounded_ticks=" + std::to_string(*settings_.bounded_ticks)
                      : std::string())
              << ")\n";
    // Origin and Kepler-1007 accessibility evidence (R-005-09): reported,
    // never assumed.
    for (const sim::SystemInfo& system : universe_.systems()) {
        if (system.is_origin) {
            std::cout << "kepler1007-server: origin system '"
                      << system.internal_designation << "' (system_id="
                      << system.system_id << ")\n";
        }
    }
    if (const auto* kepler =
            universe_.find_system_by_designation("Kepler-1007");
        kepler != nullptr) {
        std::cout << "kepler1007-server: Kepler-1007 accessible (system_id="
                  << kepler->system_id << ")\n";
    }
    const auto planet_b = universe_.find_bodies_by_display_name("Kepler-1007 b");
    if (!planet_b.empty()) {
        std::cout << "kepler1007-server: Kepler-1007 b accessible (body_id="
                  << planet_b.front()->body_id << ")\n";
    }
    std::cout << "kepler1007-server: startup complete\n";
}

void KeplerServerModule::print_final_summary() {
    if (runtime_ == nullptr || final_summary_printed_) {
        return;
    }
    final_summary_printed_ = true;
    const sim::RuntimeStats& stats = runtime_->stats();
    std::printf(
        "kepler1007-server: final stats (ticks=%llu, simulated_time_ms=%lld, "
        "step_ms=%lld, skipped_ticks=%llu)\n",
        static_cast<unsigned long long>(stats.tick_count),
        static_cast<long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                stats.simulated_time)
                .count()),
        static_cast<long long>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                stats.step_duration)
                .count()),
        static_cast<unsigned long long>(stats.skipped_ticks));
}

framework::Status KeplerServerApplication::register_modules(
    framework::Host& host,
    const hisha::runtime::config::ValidatedConfiguration& configuration,
    hisha::runtime::RuntimeControl& control) {
    ServerSettings settings;
    std::string error;
    if (!extract_server_settings(configuration, settings, error)) {
        return fail(error);
    }

    // Database module: configured connection, environment-injected
    // credential, no pool (the server holds one read-only connection).
    hisha::database::host::DatabaseModuleConfig database_config;
    database_config.connection.host = settings.database_host;
    database_config.connection.port = settings.database_port;
    database_config.connection.database = settings.database_name;
    database_config.connection.user = settings.database_user;
    database_config.connection.credential_reference =
        settings.credential_environment;
    database_config.connection.tls.mode =
        hisha::database::TlsMode::VerifyIdentity;
    database_config.connection.tls.ca_file =
        std::filesystem::path(settings.database_ca_file);
    database_config.credentials =
        std::make_shared<kepler::db::EnvironmentCredentialSource>(
            settings.credential_environment);

    if (auto status = host.register_module(std::make_unique<
            hisha::database::host::DatabaseModule>(
            std::move(database_config),
            hisha::database::mariadb::create_factory()));
        !status) {
        return status;
    }

    auto module = std::make_unique<KeplerServerModule>(
        std::move(settings), std::make_unique<sim::SteadyClock>());
    module_ = module.get();
    if (auto status = host.register_module(std::move(module)); !status) {
        module_ = nullptr;
        return status;
    }

    control_ = control;
    token_ = control.stop_token();
    return framework::Status::success();
}

hisha::runtime::StepResult KeplerServerApplication::run_once(
    std::chrono::milliseconds max_wait) {
    using namespace hisha::runtime;
    if (module_ == nullptr) {
        return {StepState::Progress,
                {RuntimeStage::Execution, RuntimeErrorCode::ApplicationFailure,
                 std::nullopt, "kepler-server module is unavailable"}};
    }
    if (completed_) {
        // Bounded completion already requested; keep finishing promptly.
        return {StepState::Complete, {}};
    }

    // Cooperative stop (SIGINT/SIGTERM observed by the Runtime, or an
    // internal request): finish without further ticks.
    if (token_.stop_requested()) {
        module_->print_final_summary();
        return {StepState::Complete, {}};
    }

    const sim::StepOutcome outcome = module_->step_runtime();
    switch (outcome) {
    case sim::StepOutcome::Advanced:
        return {StepState::Progress, {}};
    case sim::StepOutcome::Complete: {
        // Bounded execution mode finished (R-005-14): report, request
        // graceful stop, and complete (exit 0 via Runtime mapping).
        module_->print_final_summary();
        completed_ = true;
        control_.request_stop(StopMode::Graceful);
        return {StepState::Complete, {}};
    }
    case sim::StepOutcome::Wait: {
        // Bounded wait: never spin (R-005-16). Sleep at most min(max_wait,
        // next deadline); both are small (Runtime default max step wait is
        // 50 ms), so stop requests are observed promptly.
        std::chrono::nanoseconds until_tick = module_->time_until_next_tick();
        const auto max_wait_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            max_wait);
        if (until_tick > max_wait_ns) {
            until_tick = max_wait_ns;
        }
        if (until_tick > std::chrono::nanoseconds::zero()) {
            std::this_thread::sleep_for(until_tick);
        }
        return {StepState::Idle, {}};
    }
    case sim::StepOutcome::Refused:
    default:
        // The runtime is not Running and no stop was requested: an
        // unexpected state; fail closed.
        return {StepState::Progress,
                {RuntimeStage::Execution, RuntimeErrorCode::ApplicationFailure,
                 std::nullopt,
                 "simulation runtime refused a step while not stopped"}};
    }
}

} // namespace kepler::server
