// K1007-008: kepler1007-orbit-preview entry point. Read-only CLI: parses
// arguments, runs the pure preview pipeline, renders the payload to stdout,
// and optionally writes it to an explicitly requested local output file
// (contract §7: the write happens ONLY after every pipeline step succeeded).
//
// Exit statuses (contract §6): 0 success, 2 usage, 3 input, 4 pipeline,
// 5 output. Diagnostics go to stderr in the form
// `kepler1007-orbit-preview: <category>: <detail>`; stdout carries the
// payload only on success. No database, no network.

#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

#include "preview/preview.hpp"

namespace {

// Map the internal category to the diagnostic prefix vocabulary. Usage
// errors name the offending option inside the detail (contract §3).
std::string_view category_of(kepler::preview::ExitCode code) {
    switch (code) {
    case kepler::preview::ExitCode::Usage:
        return "usage";
    case kepler::preview::ExitCode::Input:
        return "input";
    case kepler::preview::ExitCode::Pipeline:
        return "pipeline";
    case kepler::preview::ExitCode::Output:
        return "output";
    case kepler::preview::ExitCode::Success:
        return "success";
    }
    return "internal";
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(static_cast<std::size_t>(argc > 0 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    try {
        const kepler::preview::ParseResult parsed =
            kepler::preview::parse_options(args);
        if (!parsed.ok) {
            std::fprintf(stderr, "kepler1007-orbit-preview: usage: %s\n",
                         parsed.error.c_str());
            return static_cast<int>(parsed.exit_code);
        }
        if (parsed.help) {
            std::fputs(kepler::preview::usage_text().c_str(), stdout);
            return 0;
        }

        // Output safety (contract §7): every check fails closed with exit 5
        // BEFORE the pipeline runs. A failed run leaves no output file.
        // Checks apply only when an output file was explicitly requested.
        if (!parsed.options.output_path.empty()) {
            std::string output_error;
            const kepler::preview::ExitCode output_check =
                kepler::preview::check_output_target(parsed.options,
                                                     output_error);
            if (output_check != kepler::preview::ExitCode::Success) {
                std::fprintf(stderr, "kepler1007-orbit-preview: output: %s\n",
                             output_error.c_str());
                return static_cast<int>(output_check);
            }
        }

        const kepler::preview::PreviewResult result =
            kepler::preview::run_preview(parsed.options);
        if (!result.ok) {
            std::fprintf(
                stderr, "kepler1007-orbit-preview: %s: %s\n",
                std::string(category_of(result.exit_code)).c_str(),
                result.error.c_str());
            return static_cast<int>(result.exit_code);
        }

        std::fputs(result.payload.c_str(), stdout);
        std::fflush(stdout);

        if (!parsed.options.output_path.empty()) {
            std::string write_error;
            const kepler::preview::ExitCode written =
                kepler::preview::write_output_file(parsed.options.output_path,
                                                   result.payload,
                                                   write_error);
            if (written != kepler::preview::ExitCode::Success) {
                std::fprintf(stderr,
                             "kepler1007-orbit-preview: output: %s\n",
                             write_error.c_str());
                return static_cast<int>(written);
            }
        }
        return 0;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "kepler1007-orbit-preview: internal: %s\n",
                     ex.what());
        return 4; // pipeline-class failure (contract §6)
    } catch (...) {
        std::fprintf(stderr,
                     "kepler1007-orbit-preview: internal: unexpected "
                     "exception\n");
        return 4;
    }
}