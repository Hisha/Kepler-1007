// K1007-005 Phase 2: kepler1007-server entry point (approved plan §2,
// assignment R-005-02/03/04/06).
//
// CLI (installed config-runtime-basic pattern):
//   kepler1007-server [--config PATH] [--set KEY=VALUE]...
//   kepler1007-server --help
//
// StandaloneRuntime owns the process lifecycle: it validates configuration
// (exit 2 before any resource acquisition), manages SIGINT/SIGTERM (opt-in,
// Linux, this initial thread), runs register_modules()/run_once(), performs
// bounded graceful shutdown, and maps the outcome to an exit status via
// process_exit_status() (0 ok, 2 config, 3 startup, 4 execution, 5 shutdown,
// 6 internal). The database password is never a CLI or config value: only
// the NAME of its environment variable is configured (see server_config.hpp).

#include <hisha/runtime/Runtime.hpp>
#include <hisha/runtime/config/Configuration.hpp>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "server/server_application.hpp"
#include "server/server_config.hpp"

namespace {

void print_usage() {
    std::cout
        << "Usage: kepler1007-server [--config PATH] [--set KEY=VALUE]...\n"
        << "\n"
        << "Configuration keys (defaults in parentheses):\n"
        << "  database.host                     (127.0.0.1)\n"
        << "  database.port                     (3306)\n"
        << "  database.name                     (required; must be kepler1007)\n"
        << "  database.user                     (required)\n"
        << "  database.ca_file                  (required; TLS CA certificate)\n"
        << "  database.credential_environment   (KEPLER_DB_PASSWORD)\n"
        << "  simulation.tick_rate_hz           (20)\n"
        << "  simulation.bounded_ticks          (optional; absent = unbounded)\n"
        << "\n"
        << "The database password is read from the environment variable named by\n"
        << "database.credential_environment; it is never a command-line or file\n"
        << "value and is never printed.\n";
}

int print_failure(const hisha::runtime::RuntimeOutcome& outcome) {
    bool reported = false;
    if (!outcome.primary.safe_message.empty()) {
        std::cerr << "kepler1007-server: " << outcome.primary.safe_message
                  << '\n';
        reported = true;
    }
    // Startup/execution failures often carry only the underlying Host error
    // (code + message + module id). Report it safely; framework messages
    // never contain credentials (the credential contract redacts values).
    if (outcome.primary.host_error.has_value()) {
        std::cerr << "kepler1007-server: " << outcome.primary.host_error->message;
        if (outcome.primary.host_error->moduleId.has_value()) {
            std::cerr << " (module=" << *outcome.primary.host_error->moduleId
                      << ')';
        }
        std::cerr << '\n';
        reported = true;
    }
    if (!reported) {
        std::cerr << "kepler1007-server: run failed (no diagnostic message "
                     "available)\n";
    }
    for (const auto& diagnostic : outcome.secondary) {
        std::cerr << "kepler1007-server: configuration diagnostic";
        if (!diagnostic.operation.empty()) {
            std::cerr << " [" << diagnostic.operation << ']';
        }
        if (!diagnostic.safe_message.empty()) {
            std::cerr << ": " << diagnostic.safe_message;
        }
        std::cerr << '\n';
    }
    if (outcome.secondary_diagnostics_dropped != 0) {
        std::cerr << "kepler1007-server: additional diagnostics dropped: "
                  << outcome.secondary_diagnostics_dropped << '\n';
    }
    return hisha::runtime::process_exit_status(outcome);
}

} // namespace

int main(int argc, char** argv) {
    hisha::runtime::config::LoadRequest request;
    std::vector<std::string> assignments;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument{argv[index]};
        if (argument == "--help") {
            print_usage();
            return EXIT_SUCCESS;
        }
        if (argument == "--config") {
            if (request.file.has_value() || index + 1 >= argc) {
                print_usage();
                return 2;
            }
            request.file = argv[++index];
            continue;
        }
        if (argument == "--set") {
            if (index + 1 >= argc) {
                print_usage();
                return 2;
            }
            assignments.emplace_back(argv[++index]);
            continue;
        }
        print_usage();
        return 2;
    }

    std::vector<hisha::runtime::config::Override> overrides;
    overrides.reserve(assignments.size());
    for (std::size_t index = 0; index < assignments.size(); ++index) {
        overrides.push_back({assignments[index], index + 1});
    }
    request.command_line_overrides = overrides;

    hisha::runtime::config::Schema schema;
    if (auto status = kepler::server::build_server_config_schema(schema);
        !status) {
        std::cerr << "kepler1007-server: could not construct configuration "
                     "schema\n";
        return EXIT_FAILURE;
    }

    // Signal management is opt-in (Linux, this initial thread) so SIGINT/
    // SIGTERM produce a cooperative, bounded shutdown with the standard exit
    // mapping (R-005-06). No application signal handlers exist.
    hisha::runtime::RuntimeOptions options;
    options.manage_process_signals = true;
    hisha::runtime::StandaloneRuntime runtime(options);
    const auto outcome = runtime.run(
        schema, request, [] {
            return std::make_unique<kepler::server::KeplerServerApplication>();
        });
    if (outcome.primary) return print_failure(outcome);
    return hisha::runtime::process_exit_status(outcome);
}
