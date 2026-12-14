// Kepler-1007 environment setup application.
//
// Proves installed HishaFramework Core SDK integration: Host lifecycle,
// owner-scoped service registration/lookup, dependency-ordered module
// startup, synchronous typed events, and explicit shutdown reporting.
// Every SDK result is checked explicitly (no assert), so behavior is
// identical in Debug and Release. The success marker is printed only after
// all checks pass; any failure prints a diagnostic and exits non-zero.

#include <framework/Host.hpp>
#include <framework/SubscriptionToken.hpp>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct EnvironmentProbed {
    int probe_id;
};

class IEnvironmentProbe {
public:
    virtual ~IEnvironmentProbe() = default;
    virtual int run_probe() = 0;
};

// Publishes a service and raises a typed event for each probe run.
class ProbeModule final : public framework::IModule, public IEnvironmentProbe {
public:
    std::string_view id() const noexcept override { return "kepler-probe"; }
    std::vector<std::string> dependencies() const override { return {}; }

    framework::Status initialize(framework::ModuleContext& context) override {
        events_ = &context.events();
        return context.register_service<IEnvironmentProbe>(this);
    }
    framework::Status start() override { return framework::Status::success(); }
    framework::Status stop() override { return framework::Status::success(); }
    framework::Status cleanup() override {
        events_ = nullptr;
        return framework::Status::success();
    }

    int run_probe() override {
        if (events_ == nullptr) {
            return -1;
        }
        ++probe_id_;
        if (const auto status = events_->publish(EnvironmentProbed{probe_id_}); !status) {
            return -1;
        }
        return probe_id_;
    }

private:
    framework::EventBus* events_{nullptr};
    int probe_id_{0};
};

// Depends on the probe module, consumes its service, and observes its event.
class AuditorModule final : public framework::IModule {
public:
    std::string_view id() const noexcept override { return "kepler-auditor"; }
    std::vector<std::string> dependencies() const override { return {"kepler-probe"}; }

    framework::Status initialize(framework::ModuleContext& context) override {
        probe_ = context.get_service<IEnvironmentProbe>();
        if (probe_ == nullptr) {
            return framework::Status::failure({framework::ErrorCode::MissingDependency,
                                               "IEnvironmentProbe is unavailable"});
        }
        subscription_ = context.subscribe<EnvironmentProbed>(
            [this](const EnvironmentProbed& event) { observed_ = event.probe_id; });
        return framework::Status::success();
    }
    framework::Status start() override {
        return probe_->run_probe() > 0
                   ? framework::Status::success()
                   : framework::Status::failure({framework::ErrorCode::EventDispatchFailure,
                                                 "Probe event failed"});
    }
    framework::Status stop() override {
        subscription_.cancel();
        probe_ = nullptr;
        return framework::Status::success();
    }
    framework::Status cleanup() override { return framework::Status::success(); }

    int observed() const noexcept { return observed_; }

private:
    IEnvironmentProbe* probe_{nullptr};
    framework::SubscriptionToken subscription_;
    int observed_{0};
};

} // namespace

int main() {
    framework::Host host;
    auto auditor = std::make_unique<AuditorModule>();
    const AuditorModule* auditor_module = auditor.get();

    // Register the dependent first: dependency order, not registration
    // order, must drive the resolved lifecycle.
    if (const auto status = host.register_module(std::move(auditor)); !status) {
        std::cerr << "kepler1007: auditor registration failed: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (const auto status = host.register_module(std::make_unique<ProbeModule>()); !status) {
        std::cerr << "kepler1007: probe registration failed: "
                  << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (const auto status = host.initialize_modules(); !status) {
        std::cerr << "kepler1007: initialize failed: " << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (const auto status = host.start_modules(); !status) {
        std::cerr << "kepler1007: start failed: " << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (auditor_module->observed() != 1) {
        std::cerr << "kepler1007: observed probe mismatch: "
                  << auditor_module->observed() << " != 1\n";
        return EXIT_FAILURE;
    }
    if (const auto status = host.shutdown(); !status) {
        std::cerr << "kepler1007: shutdown failed: " << status.error().message << '\n';
        return EXIT_FAILURE;
    }
    if (!host.is_closed()) {
        std::cerr << "kepler1007: host not closed after explicit shutdown\n";
        return EXIT_FAILURE;
    }

    std::cout << "Kepler-1007: HishaFramework Core integration verified"
              << " (observed probe: " << auditor_module->observed() << ")\n";
    return EXIT_SUCCESS;
}
