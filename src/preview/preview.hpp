#pragma once

// K1007-008: read-only orbital preview CLI core
// (assignments/K1007-008/preview-contract.md — normative contract).
//
// Consumes ONLY the pure catalog/generation core (parse -> select ->
// adapter -> eligibility -> completion) over a locally pinned offline
// snapshot or an explicitly supplied offline fixture. No database, no
// network, no environment inputs, no write-capable options; the only side
// effect is an explicitly requested local output file (preview-contract
// §7). The payload is deterministic: no wall-clock, no filesystem paths,
// no locale (contract §5).
//
// Seeded physical constants are offline copies of migrations/
// V001__foundation.sql game_constants (same pattern as
// tests/test_snapshot_generation.cpp:144-163); they are never loaded from
// a database here.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/observations.hpp"

namespace kepler::preview {

// ── Pinned identities (preview-contract §2.1, §5) ─────────────────────────

inline constexpr const char* kSchemaVersion = "k1007-orbit-preview/1";
inline constexpr std::uint64_t kDefaultSeed = 20261215;
inline constexpr std::uint64_t kPinnedSnapshotBytes = 15296268ULL;
inline constexpr const char* kPinnedSnapshotSha256 =
    "0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c";
inline constexpr std::size_t kPinnedSelectionTarget = 101;

// Bounded diagnostic lists in summary mode (contract §4.2).
inline constexpr std::size_t kBoundedListCap = 64;

// ── Exit statuses (contract §6) ────────────────────────────────────────────

enum class ExitCode : int {
    Success = 0,
    Usage = 2,   // unknown/conflicting options, bad values, unknown identifier
    Input = 3,   // missing file, bad pin, CSV/selection contract violation
    Pipeline = 4, // adapter/eligibility/completion hard failure (fail closed)
    Output = 5,  // unsafe or unwritable output target
};

// Diagnostic category token used in the `kepler1007-orbit-preview: <category>:
// <detail>` stderr form (contract §6).
std::string_view to_string(ExitCode value);

enum class InputMode { PinnedSnapshot, Fixture };
enum class Mode { Summary, System, Planet };

std::string_view to_string(InputMode value);
std::string_view to_string(Mode value);

// ── Options ────────────────────────────────────────────────────────────────

struct Options {
    std::string snapshot_path; // --snapshot (exactly one input)
    std::string fixture_path;  // --fixture
    std::string system;        // --system (at most one selection)
    std::string planet;        // --planet
    std::string format{"text"}; // text | json
    std::string output_path;   // --output (optional local file)
    bool force{false};         // --force (overwrite existing output)
    std::uint64_t seed{kDefaultSeed};

    std::string input_path() const {
        return snapshot_path.empty() ? fixture_path : snapshot_path;
    }
    InputMode input_mode() const {
        return snapshot_path.empty() ? InputMode::Fixture : InputMode::PinnedSnapshot;
    }
    Mode mode() const {
        if (!system.empty()) {
            return Mode::System;
        }
        if (!planet.empty()) {
            return Mode::Planet;
        }
        return Mode::Summary;
    }
};

struct ParseResult {
    bool ok{false};
    bool help{false}; // --help seen (usage text, exit 0)
    ExitCode exit_code{ExitCode::Usage};
    Options options;
    std::string error; // actionable diagnostic (names the option/value)
};

// Parses argv-style arguments (argv[0] excluded). Fails closed with
// ExitCode::Usage on any contract violation (contract §3, §6).
ParseResult parse_options(const std::vector<std::string>& args);

std::string usage_text();

// ── Preview execution ──────────────────────────────────────────────────────

struct PreviewResult {
    bool ok{false};
    ExitCode exit_code{ExitCode::Usage};
    std::string error;   // diagnostic; empty on success
    std::string payload; // rendered canonical payload (text or json)
};

// Runs the full read-only preview: reads + pins the input, runs the pure
// pipeline, resolves the selection scope, renders the payload. Never
// writes any file (output handling is separate — contract §7).
PreviewResult run_preview(const Options& options);

// ── Output file safety (contract §7) ───────────────────────────────────────

// Validates the --output target against the input file and the filesystem.
// Returns ExitCode::Output with an actionable diagnostic on any violation;
// ExitCode::Success when the target is safe to write. Empty path is a
// Usage error (the caller should not offer --output at all then).
ExitCode check_output_target(const Options& options, std::string& error_out);

// Writes the payload to the (already validated) output path. Returns
// ExitCode::Output with the OS reason on failure.
ExitCode write_output_file(const std::string& path, std::string_view payload,
                           std::string& error_out);

} // namespace kepler::preview