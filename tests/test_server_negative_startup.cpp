// K1007-005 Phase 6: deterministic server startup negative checks
// (assignment R-005-04/18).
//
// Runs the kepler1007-server binary itself and asserts BOTH the process
// exit status and the safe diagnostic output for every configuration
// failure path. All cases fail during configuration loading, before any
// module registration, connection, or I/O — no database, no network, no
// environment dependency (the cases never reach credential loading).
//
// Exit-status contract (StandaloneRuntime mapping):
//   0 = --help; 2 = invalid configuration/CLI. A startup failure that
//   requires a database (exit 3) is NOT covered here (it needs a DB); it is
//   exercised by the live acceptance runs and recorded as assignment
//   evidence.

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

struct RunResult final {
    int exit_status{-1};
    std::string output;
};

RunResult run_server(const std::vector<std::string>& arguments,
                     const std::filesystem::path& output_file) {
    std::string command = "\"" + std::string(KEPLER_SERVER_BINARY) + "\"";
    for (const std::string& argument : arguments) {
        command += " ";
        // Every argument below is a fixed literal controlled by this test
        // (no user input, no shell metacharacters); double quotes protect
        // against embedded spaces only.
        command += "\"" + argument + "\"";
    }
    command += " >\"" + output_file.string() + "\" 2>&1";

    RunResult result;
    const int status = std::system(command.c_str());
    if (status == -1) {
        result.exit_status = -1;
        return result;
    }
    if (WIFEXITED(status)) {
        result.exit_status = WEXITSTATUS(status);
    }
    std::ifstream in(output_file);
    std::string line;
    while (std::getline(in, line)) {
        result.output += line;
        result.output += '\n';
    }
    return result;
}

void expect_failure(const std::vector<std::string>& arguments, int expected,
                    const std::string& needle, const std::string& what,
                    const std::filesystem::path& output_file) {
    const RunResult result = run_server(arguments, output_file);
    check(result.exit_status == expected,
          what + " (exit status " + std::to_string(result.exit_status) +
              ", expected " + std::to_string(expected) + "; output: " +
              result.output + ")");
    check(result.output.find(needle) != std::string::npos,
          what + " (output missing '" + needle + "'; output: " +
              result.output + ")");
}

} // namespace

int main() {
    const std::filesystem::path output_file =
        std::filesystem::temp_directory_path() /
        ("kepler1007-server-negative-" +
         std::to_string(static_cast<unsigned long>(::getpid())) + ".out");
    struct Guard final {
        std::filesystem::path path;
        ~Guard() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } guard{output_file};

    const std::vector<std::string> valid_required = {
        "--set", "database.name=kepler1007",
        "--set", "database.user=kepler_server",
        "--set", "database.ca_file=/nonexistent-ca.pem"};

    // --help succeeds with usage output (exit 0).
    {
        const RunResult result = run_server({"--help"}, output_file);
        check(result.exit_status == 0,
              "NEG-help-exit-0 (output: " + result.output + ")");
        check(result.output.find("Usage: kepler1007-server") !=
                  std::string::npos,
              "NEG-help-usage-output");
    }

    // No configuration at all: required keys missing -> exit 2 before I/O.
    expect_failure({}, 2, "required configuration key is missing",
                   "NEG-no-config-rejected", output_file);

    // Invalid tick rate -> exit 2 with the constraint message.
    {
        std::vector<std::string> arguments = valid_required;
        arguments.insert(arguments.end(), {"--set", "simulation.tick_rate_hz=0"});
        expect_failure(arguments, 2,
                       "simulation.tick_rate_hz must be between 1 and 1000",
                       "NEG-invalid-tick-rate-rejected", output_file);
    }

    // Wrong database name -> exit 2 via the cross-validator.
    {
        std::vector<std::string> arguments = {
            "--set", "database.name=some-other-db",
            "--set", "database.user=kepler_server",
            "--set", "database.ca_file=/nonexistent-ca.pem"};
        expect_failure(arguments, 2, "database.name must be 'kepler1007'",
                       "NEG-wrong-database-name-rejected", output_file);
    }

    // Unknown key -> exit 2.
    {
        std::vector<std::string> arguments = valid_required;
        arguments.insert(arguments.end(), {"--set", "bogus.key=1"});
        expect_failure(arguments, 2, "configuration diagnostic [bogus.key]",
                       "NEG-unknown-key-rejected", output_file);
    }

    // Missing configuration file -> exit 2.
    expect_failure({"--config", "/nonexistent/kepler-server.conf"}, 2,
                   "configuration file could not be opened",
                   "NEG-missing-file-rejected", output_file);

    // Malformed CLI argument -> exit 2 with usage.
    expect_failure({"--bogus-flag"}, 2, "Usage: kepler1007-server",
                   "NEG-bogus-flag-rejected", output_file);

    std::cout << "kepler_server_negative_startup: "
              << (g_checks - g_failures) << "/" << g_checks
              << " checks passed\n";
    return g_failures == 0 ? 0 : 1;
}
