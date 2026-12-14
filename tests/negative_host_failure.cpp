// Kepler-1007 negative integration test: meaningful SDK failure path.
//
// Verifies documented Host startup-failure behavior from the installed Core
// contract (framework/Host.hpp and recipes/core/host-services-events.md):
//   - start_modules() preserves the failing module's structured error
//     (code, message, module id);
//   - rollback stops the successfully started module and cleans up every
//     module whose initialize() was attempted, in reverse order;
//   - the failed module never receives stop() (its start did not complete);
//   - registration is closed after a startup attempt
//     (InvalidLifecycleOperation), and rejected modules are destroyed;
//   - explicit shutdown() after rollback succeeds without re-invoking
//     already-rolled-back lifecycle callbacks.
//
// Exit 0 only if all assertions hold; otherwise a diagnostic is printed to
// stderr. No assert is used, so the checks remain active in Release.

#include <framework/Host.hpp>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& description) {
    if (!condition) {
        std::cerr << "kepler1007 negative test FAIL: " << description << '\n';
        ++failures;
    }
}

class TrackingModule final : public framework::IModule {
public:
    TrackingModule(std::string module_id, std::vector<std::string> deps,
                   bool fail_at_start)
        : id_(std::move(module_id)),
          dependencies_(std::move(deps)),
          fail_at_start_(fail_at_start) {}

    std::string_view id() const noexcept override { return id_; }
    std::vector<std::string> dependencies() const override { return dependencies_; }

    framework::Status initialize(framework::ModuleContext&) override {
        ++initialize_calls;
        return framework::Status::success();
    }
    framework::Status start() override {
        ++start_calls;
        if (fail_at_start_) {
            return framework::Status::failure(
                {framework::ErrorCode::ModuleStartFailure, "injected start failure"});
        }
        return framework::Status::success();
    }
    framework::Status stop() override {
        ++stop_calls;
        return framework::Status::success();
    }
    framework::Status cleanup() override {
        ++cleanup_calls;
        return framework::Status::success();
    }

    int initialize_calls = 0;
    int start_calls = 0;
    int stop_calls = 0;
    int cleanup_calls = 0;

private:
    std::string id_;
    std::vector<std::string> dependencies_;
    bool fail_at_start_;
};

} // namespace

int main() {
    framework::Host host;

    // Register the dependent first: dependency order, not registration
    // order, must drive the resolved lifecycle.
    auto healthy = std::make_unique<TrackingModule>("healthy", std::vector<std::string>{}, false);
    auto* healthy_ptr = healthy.get();
    auto failing = std::make_unique<TrackingModule>(
        "failing", std::vector<std::string>{"healthy"}, true);
    auto* failing_ptr = failing.get();

    if (const auto status = host.register_module(std::move(healthy)); !status) {
        std::cerr << "kepler1007 negative test: unexpected registration failure: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (const auto status = host.register_module(std::move(failing)); !status) {
        std::cerr << "kepler1007 negative test: unexpected registration failure: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }

    const auto init_status = host.initialize_modules();
    check(init_status.is_success(), "initialize_modules succeeds");
    if (!init_status) {
        std::cerr << "kepler1007 negative test: initialize error: "
                  << init_status.error().message << '\n';
        return EXIT_FAILURE;
    }

    const auto start_status = host.start_modules();
    check(start_status.is_error(), "start_modules reports failure");
    if (start_status.is_error()) {
        const auto& error = start_status.error();
        check(error.code == framework::ErrorCode::ModuleStartFailure,
              "primary error code preserved (ModuleStartFailure)");
        check(error.message.find("injected start failure") != std::string::npos,
              "primary error message preserved");
        check(error.moduleId.has_value() && *error.moduleId == "failing",
              "failing module id attached to the error");
    }

    // Rollback evidence: "healthy" started successfully, so rollback must
    // have stopped it and cleaned it up exactly once. "failing" never
    // completed start(), so it must not be stopped; its cleanup() runs
    // because its initialize() was attempted.
    check(healthy_ptr->initialize_calls == 1, "healthy initialized exactly once");
    check(healthy_ptr->start_calls == 1, "healthy started exactly once");
    check(healthy_ptr->stop_calls == 1, "healthy stopped exactly once during rollback");
    check(healthy_ptr->cleanup_calls == 1, "healthy cleaned up exactly once during rollback");
    check(failing_ptr->initialize_calls == 1, "failing initialized exactly once");
    check(failing_ptr->start_calls == 1, "failing started exactly once");
    check(failing_ptr->stop_calls == 0, "failed module never stopped");
    check(failing_ptr->cleanup_calls == 1, "failed module cleaned up (initialize attempted)");

    // Registration gate: once startup was attempted, further registration
    // is rejected with InvalidLifecycleOperation. Rejected modules are
    // destroyed immediately and the Host retains no ownership, so the
    // moved-from unique_ptr must be empty (checked without dereferencing).
    auto extra = std::make_unique<TrackingModule>("extra", std::vector<std::string>{}, false);
    const auto reg_status = host.register_module(std::move(extra));
    check(reg_status.is_error() &&
              reg_status.error().code == framework::ErrorCode::InvalidLifecycleOperation,
          "registration after startup attempt rejected with InvalidLifecycleOperation");
    check(extra == nullptr, "rejected module ownership released (unique_ptr emptied)");

    // Repeated lifecycle entry points are rejected after any attempt.
    const auto reinit_status = host.initialize_modules();
    check(reinit_status.is_error() &&
              reinit_status.error().code == framework::ErrorCode::InvalidLifecycleOperation,
          "second initialize_modules rejected with InvalidLifecycleOperation");
    const auto restart_status = host.start_modules();
    check(restart_status.is_error() &&
              restart_status.error().code == framework::ErrorCode::InvalidLifecycleOperation,
          "second start_modules rejected with InvalidLifecycleOperation");

    // Explicit shutdown after rollback succeeds without re-invoking
    // already-rolled-back callbacks (rollback cleared its state).
    const auto shutdown_status = host.shutdown();
    check(shutdown_status.is_success(), "shutdown succeeds after rollback");
    check(host.is_closed(), "host closed after shutdown");
    check(healthy_ptr->stop_calls == 1 && healthy_ptr->cleanup_calls == 1,
          "shutdown does not re-invoke rolled-back healthy callbacks");
    check(failing_ptr->stop_calls == 0 && failing_ptr->cleanup_calls == 1,
          "shutdown does not re-invoke rolled-back failing callbacks");

    if (failures != 0) {
        std::cerr << "kepler1007 negative test: " << failures
                  << " check(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "Kepler-1007: negative SDK test verified"
              << " (startup failure preserved, rollback observed)\n";
    return EXIT_SUCCESS;
}
