#pragma once

// K1007-005 Phase 2/4/5: server application and module wiring
// (approved plan §2, assignment R-005-04/05/06/14).
//
// KeplerServerApplication implements hisha::runtime::IStandaloneApplication:
//   - register_modules(): builds the SDK DatabaseModule (id "database",
//     MariaDB provider, no pool, credentials via EnvironmentCredentialSource
//     — the KEPLER_DB_* contract) and the application KeplerServerModule
//     (id "kepler-server", dependency "database");
//   - run_once(): one bounded caller-thread step of the fixed-step runtime;
//     observes the StopToken (SIGINT/SIGTERM are handled by the SDK Runtime,
//     never by application handlers) and the bounded tick limit.
//
// KeplerServerModule owns the database connection lifetime and the startup
// pipeline: connect → verify startup state (identity, migrations, catalog)
// → load the universe → construct and start the fixed-step runtime. Any
// failure is a framework::Status failure with an actionable message, which
// the Runtime maps to a startup failure (non-zero exit). No migrations, no
// importer, no writes (R-005-05); only SELECT statements run (R-005-10).

#include <hisha/runtime/Runtime.hpp>

#include <framework/Host.hpp>
#include <framework/IModule.hpp>
#include <hisha/database/Database.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "server/server_config.hpp"
#include "sim/fixed_step_runtime.hpp"
#include "sim/simulation_clock.hpp"
#include "sim/universe.hpp"

namespace kepler::server {

// Application module: startup pipeline + simulation ownership.
class KeplerServerModule final : public framework::IModule {
public:
    KeplerServerModule(ServerSettings settings,
                       std::unique_ptr<sim::IClock> clock) noexcept;
    ~KeplerServerModule() override;

    std::string_view id() const noexcept override { return "kepler-server"; }
    std::vector<std::string> dependencies() const override { return {"database"}; }

    framework::Status initialize(framework::ModuleContext& context) override;
    framework::Status start() override;
    framework::Status stop() override;
    framework::Status cleanup() override;

    // Run-loop stepping (called by the application's run_once).
    sim::StepOutcome step_runtime() noexcept {
        return runtime_ == nullptr ? sim::StepOutcome::Refused
                                   : runtime_->step();
    }
    std::chrono::nanoseconds time_until_next_tick() const noexcept {
        return runtime_ == nullptr ? std::chrono::nanoseconds::zero()
                                   : runtime_->time_until_next_tick();
    }
    [[nodiscard]] const sim::Universe& universe() const noexcept {
        return universe_;
    }
    [[nodiscard]] const sim::FixedStepRuntime* runtime() const noexcept {
        return runtime_.get();
    }
    void print_startup_summary() const;
    // Prints the final tick/time statistics exactly once (guarded): from
    // run_once on bounded completion, and from stop() on a Runtime-observed
    // stop (SIGINT/SIGTERM), where the Runtime may not re-enter run_once.
    void print_final_summary();

private:
    framework::Status run_startup_pipeline();

    ServerSettings settings_;
    std::unique_ptr<sim::IClock> clock_;
    hisha::database::IConnectionFactory* factory_{nullptr};
    std::unique_ptr<hisha::database::IConnection> connection_;
    sim::Universe universe_;
    std::unique_ptr<sim::FixedStepRuntime> runtime_;
    bool started_{false};
    bool cleaned_{false};
    bool final_summary_printed_{false};
};

// StandaloneRuntime application: module registration + bounded stepping.
class KeplerServerApplication final : public hisha::runtime::IStandaloneApplication {
public:
    framework::Status register_modules(
        framework::Host& host,
        const hisha::runtime::config::ValidatedConfiguration& configuration,
        hisha::runtime::RuntimeControl& control) override;

    hisha::runtime::StepResult run_once(std::chrono::milliseconds max_wait) override;

private:
    hisha::runtime::RuntimeControl control_;
    hisha::runtime::StopToken token_;
    KeplerServerModule* module_{nullptr};
    bool completed_{false};
};

} // namespace kepler::server
