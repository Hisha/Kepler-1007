// K1007-008: read-only orbital preview CLI implementation. The normative
// contract is assignments/K1007-008/preview-contract.md (schema
// `k1007-orbit-preview/1`).
//
// Pure pipeline only: read + pin -> strict parse -> deterministic selection
// -> offline input adapter -> eligibility -> completion -> render. No
// database, no network, no environment inputs, no clock, no locale, no
// global RNG. The only side effect is an explicitly requested local output
// file (contract §7), written ONLY after every pipeline step succeeded — a
// failed run leaves no output file behind.
//
// The μ cross-check is RECOMPUTED by the preview (contract §4.4) with the
// same pure function (mu_from_parent_mass) and the same mass conversions
// as the completion core, under exactly the core's condition
// (completion.cpp:203-218, 327-343); a permanent test pins the recomputed
// relative_difference against the core's flag strings for all mismatched
// planets (algorithm_version 0.1.0 coupling is documented in the contract).

#include "preview/preview.hpp"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <vector>

#include "catalog/csv_parser.hpp"
#include "catalog/normalize.hpp"
#include "catalog/selection.hpp"
#include "catalog/sha256.hpp"
#include "catalog/tap_query.hpp"
#include "generation/completion.hpp"
#include "generation/config.hpp"
#include "generation/eligibility.hpp"
#include "generation/observations.hpp"
#include "generation/orbital_math.hpp"

namespace kepler::preview {

// ── Exit-code / mode vocabulary (contract §6) ───────────────────────────────

std::string_view to_string(ExitCode value) {
    switch (value) {
    case ExitCode::Success:
        return "success";
    case ExitCode::Usage:
        return "usage";
    case ExitCode::Input:
        return "input";
    case ExitCode::Pipeline:
        return "pipeline";
    case ExitCode::Output:
        return "output";
    }
    return "unknown";
}

std::string_view to_string(InputMode value) {
    switch (value) {
    case InputMode::PinnedSnapshot:
        return "pinned_snapshot";
    case InputMode::Fixture:
        return "fixture";
    }
    return "unknown";
}

std::string_view to_string(Mode value) {
    switch (value) {
    case Mode::Summary:
        return "summary";
    case Mode::System:
        return "system";
    case Mode::Planet:
        return "planet";
    }
    return "unknown";
}

std::string usage_text() {
    return std::format(
        "kepler1007-orbit-preview — read-only orbital preview "
        "(schema {})\n"
        "\n"
        "Usage:\n"
        "  kepler1007-orbit-preview [options]\n"
        "\n"
        "Input (exactly one required):\n"
        "  --snapshot PATH    pinned offline K1007-004 snapshot CSV "
        "(identity enforced)\n"
        "  --fixture  PATH    explicit offline fixture CSV (73-column "
        "schema enforced)\n"
        "\n"
        "Selection (at most one; default = bounded summary):\n"
        "  --system HOSTNAME  preview one host system (eligibility + all "
        "its drafts)\n"
        "  --planet   NAME    preview one planet (must resolve uniquely)\n"
        "\n"
        "Output:\n"
        "  --format text|json   payload format (default: text)\n"
        "  --output PATH        also write the payload to this local file\n"
        "  --force              allow overwriting an existing --output file\n"
        "\n"
        "Run parameters:\n"
        "  --seed N             uint64 generation seed (default {}, "
        "pinned)\n"
        "  --help               this usage text, exit 0\n"
        "\n"
        "Exit statuses:\n"
        "  0 success   2 usage   3 input   4 pipeline   5 output\n"
        "\n"
        "Read-only: no database, no network, no environment inputs. The "
        "only side\n"
        "effect is an explicitly requested local output file (--output).\n",
        kSchemaVersion, kDefaultSeed);
}

namespace {

// ── Seeded constants (offline copies of migrations/V001__foundation.sql
// game_constants seed values — same pattern as
// tests/test_snapshot_generation.cpp:144-163; never loaded from a database
// here, contract §1). ───────────────────────────────────────────────────────

catalog::UnitConstants seeded_unit_constants() {
    catalog::UnitConstants constants;
    constants.solar_mass_kg = 1.98847e30;
    constants.earth_mass_kg = 5.9722e24;
    constants.earth_radius_m = 6.371e6;
    constants.solar_radius_m = 6.957e8;
    constants.solar_luminosity_w = 3.828e26;
    return constants;
}

generation::GenerationConstants seeded_generation_constants() {
    generation::GenerationConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = 6.67430e-11;
    constants.astronomical_unit_m = 1.495978707e11;
    constants.units = seeded_unit_constants();
    return constants;
}

// ── Stable flag vocabulary (completion core) ────────────────────────────────

constexpr std::string_view kMuMismatchFlagPrefix = "mu_crosscheck_mismatch";
constexpr std::string_view kLowQualityTperiFlagPrefix = "low_quality_tperi";
constexpr std::string_view kLowQualityTperiFlagDetailPrefix =
    "low_quality_tperi: ";
constexpr std::string_view kNormalizationGuardFlagPrefix =
    "normalization_guard:";

// ── Serialization helpers (contract §5) ─────────────────────────────────────

// Doubles via std::format shortest round-trip (locale-independent).
// Non-finite values render as null — defensive only; the core guarantees
// finite values on every completed draft.
std::string format_double(double value) {
    if (!std::isfinite(value)) {
        return "null";
    }
    return std::format("{}", value);
}

// JSON escaping covers `\"`, `\\`, and control characters < 0x20 (lowercase
// \u00xx); valid UTF-8 passes through unescaped (byte-deterministic,
// contract §5).
std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        default:
            if (c < 0x20) {
                static constexpr char kHex[] = "0123456789abcdef";
                out += "\\u00";
                out.push_back(kHex[(c >> 4) & 0xFU]);
                out.push_back(kHex[c & 0xFU]);
            } else {
                out.push_back(ch);
            }
        }
    }
    return out;
}

std::string json_quoted(std::string_view text) {
    return "\"" + json_escape(text) + "\"";
}

std::string value_state_text(generation::ValueState state) {
    switch (state) {
    case generation::ValueState::Observed:
        return "observed";
    case generation::ValueState::Missing:
        return "missing";
    case generation::ValueState::Malformed:
        return "malformed";
    }
    return "missing";
}

// ── Element value/unit tables (contract §4.3, REQ-008-006) ─────────────────

const generation::ElementProvenance* find_element(
    const generation::OrbitDraft& draft, std::string_view key) {
    for (const generation::ElementProvenance& element : draft.elements) {
        if (element.element_key == key) {
            return &element;
        }
    }
    return nullptr;
}

// The draft's scalar storage for one element key (epoch_game_us is an
// integer; every other element is a double).
std::string element_value_text(const std::string& key,
                               const generation::OrbitDraft& draft) {
    if (key == "semi_major_axis_m") {
        return format_double(draft.semi_major_axis_m);
    }
    if (key == "eccentricity") {
        return format_double(draft.eccentricity);
    }
    if (key == "inclination_deg") {
        return format_double(draft.inclination_deg);
    }
    if (key == "lon_asc_node_deg") {
        return format_double(draft.lon_asc_node_deg);
    }
    if (key == "arg_periapsis_deg") {
        return format_double(draft.arg_periapsis_deg);
    }
    if (key == "mean_anomaly_at_epoch_deg") {
        return format_double(draft.mean_anomaly_at_epoch_deg);
    }
    if (key == "epoch_game_us") {
        return std::format("{}", draft.epoch_game_us);
    }
    if (key == "mu_m3_s2") {
        return format_double(draft.mu_m3_s2);
    }
    return "null"; // unreachable: kElementKeys is fixed
}

// Explicit element units. The epoch unit is the UTF-8 micro sign "µs"
// (valid UTF-8 passes through unescaped per contract §5).
std::string element_unit_text(const std::string& key) {
    if (key == "semi_major_axis_m") {
        return "m";
    }
    if (key == "eccentricity") {
        return ""; // dimensionless
    }
    if (key == "inclination_deg" || key == "lon_asc_node_deg" ||
        key == "arg_periapsis_deg" || key == "mean_anomaly_at_epoch_deg") {
        return "deg";
    }
    if (key == "epoch_game_us") {
        return "\xc2\xb5s"; // "µs" (UTF-8)
    }
    if (key == "mu_m3_s2") {
        return "m^3/s^2";
    }
    return ""; // unreachable
}

// ── μ cross-check recompute (contract §4.4) ─────────────────────────────────

struct MuCrosscheckReport {
    bool performed{false};
    std::string not_performed_reason;
    bool have_relative{false};
    double mu_relative_m3_s2{0};
    bool have_parent{false};
    double mu_parent_m3_s2{0};
    bool have_difference{false};
    double relative_difference{0};
    double tolerance{0};
    bool flagged{false};
};

// Mirrors completion.cpp:203-218 (mass conversions) and completion.cpp:
// 327-343 (cross-check condition + formula) EXACTLY: same pure function
// (mu_from_parent_mass), same unit conversions, same predicate. The
// selected μ IS the relative-orbit μ in that branch, so the recomputed
// relative_difference is bit-identical to the core's on this platform.
MuCrosscheckReport report_mu_crosscheck(
    const generation::OrbitDraft& draft, const generation::HostInputs* host,
    const generation::PlanetInputs* planet,
    const generation::GenerationConstants& constants,
    const generation::GenerationConfig& config) {
    MuCrosscheckReport report;
    report.tolerance = config.mu_crosscheck_relative_tolerance;
    if (host == nullptr || planet == nullptr) {
        // Unreachable: drafts derive from the adapter inputs. Reported,
        // never silently skipped (contract §6).
        report.not_performed_reason =
            "input adapter record missing (pipeline defect)";
        return report;
    }
    if (draft.state != generation::DraftState::Completed) {
        report.not_performed_reason = std::format(
            "draft state '{}': no mu was selected",
            generation::to_string(draft.state));
        return report;
    }
    if (draft.mu_source == "derived_from_parent_mass") {
        report.not_performed_reason =
            "mu selected from parent mass (R-CMP-MU2); the relative-orbit "
            "cross-check applies to derived_from_relative_orbit only";
        return report;
    }
    if (draft.mu_source != "derived_from_relative_orbit") {
        report.not_performed_reason = "no mu source recorded (pipeline defect)";
        return report;
    }
    // The core's exact condition (completion.cpp:204-218, 329).
    const bool host_mass_ok =
        host->st_mass.state == generation::ValueState::Observed &&
        host->st_mass.value && std::isfinite(*host->st_mass.value) &&
        *host->st_mass.value > 0.0;
    const bool planet_mass_observed =
        planet->pl_bmasse.state == generation::ValueState::Observed &&
        planet->pl_bmasse.value && std::isfinite(*planet->pl_bmasse.value);
    if (!planet_mass_observed) {
        report.not_performed_reason = "planet mass not reported (pl_bmasse)";
        return report;
    }
    if (!host_mass_ok) {
        report.not_performed_reason =
            "host mass not observed/finite/positive (st_mass)";
        return report;
    }
    const double host_mass_kg =
        *host->st_mass.value * constants.units.solar_mass_kg;
    const double planet_mass_kg =
        *planet->pl_bmasse.value * constants.units.earth_mass_kg;
    report.performed = true;
    report.have_relative = true;
    report.mu_relative_m3_s2 = draft.mu_m3_s2;
    report.have_parent = true;
    report.mu_parent_m3_s2 = generation::mu_from_parent_mass(
        constants.gravitational_constant_m3_kg1_s2, host_mass_kg,
        planet_mass_kg);
    report.have_difference = true;
    report.relative_difference =
        std::abs(report.mu_relative_m3_s2 - report.mu_parent_m3_s2) /
        report.mu_parent_m3_s2;
    report.flagged = report.relative_difference > report.tolerance;
    return report;
}

// ── Input index (deterministic map lookups; no unordered iteration) ─────────

struct InputIndex {
    std::map<std::string, const generation::HostInputs*> hosts;
    std::map<std::string,
             std::map<std::string, const generation::PlanetInputs*>>
        planets;
};

InputIndex build_input_index(const generation::GenerationInputs& inputs) {
    InputIndex index;
    for (const generation::HostInputs& host : inputs.hosts) {
        index.hosts[host.hostname] = &host;
        for (const generation::PlanetInputs& planet : host.planets) {
            index.planets[host.hostname][planet.pl_name] = &planet;
        }
    }
    return index;
}

const generation::HostInputs* find_host(const InputIndex& index,
                                        const std::string& hostname) {
    const auto it = index.hosts.find(hostname);
    return it == index.hosts.end() ? nullptr : it->second;
}

const generation::PlanetInputs* find_planet(const InputIndex& index,
                                            const std::string& system,
                                            const std::string& planet) {
    const auto host_it = index.hosts.find(system);
    if (host_it == index.hosts.end()) {
        return nullptr;
    }
    const auto& planets = host_it->second;
    (void)planets;
    const auto planet_it = index.planets.at(system).find(planet);
    return planet_it == index.planets.at(system).end() ? nullptr
                                                       : planet_it->second;
}

// ── Render context (contract §4.3) ──────────────────────────────────────────

struct RenderContext {
    Mode mode{Mode::Summary};
    std::uint64_t seed{kDefaultSeed};
    InputMode input_mode{InputMode::Fixture};
    std::string input_sha256;
    std::uint64_t input_bytes{0};
    std::size_t selection_target{0};
    const catalog::SelectionResult* selection{nullptr};
    const generation::GenerationConfig* config{nullptr};
    const generation::EligibilityResult* eligibility{nullptr};
    const std::vector<generation::OrbitDraft>* drafts{nullptr};
    const std::vector<MuCrosscheckReport>* mu_reports{nullptr};
    const InputIndex* index{nullptr};
    // Indices (into drafts) of the drafts in scope for selection modes;
    // empty in summary mode (contract §4.1: summary never dumps all
    // systems).
    std::vector<std::size_t> scope_indices;
};

// ── Pipeline-wide draft statistics (shared by both renderers) ───────────────

struct DraftStats {
    std::size_t total{0};
    std::size_t completed{0};
    std::size_t uncompleted{0};
    std::size_t blocked{0};
    std::size_t mu_relative{0};
    std::size_t mu_parent{0};
    std::size_t mu_flags{0};
    std::size_t low_quality_flags{0};
    std::size_t guard_flags{0};
    std::size_t tperi_derived_m0{0};
    std::size_t generated_m0{0};
};

DraftStats compute_draft_stats(const RenderContext& ctx) {
    DraftStats stats;
    stats.total = ctx.drafts->size();
    for (const generation::OrbitDraft& draft : *ctx.drafts) {
        switch (draft.state) {
        case generation::DraftState::Completed:
            ++stats.completed;
            break;
        case generation::DraftState::Uncompleted:
            ++stats.uncompleted;
            break;
        case generation::DraftState::Blocked:
            ++stats.blocked;
            break;
        }
        if (draft.mu_source == "derived_from_relative_orbit") {
            ++stats.mu_relative;
        } else if (draft.mu_source == "derived_from_parent_mass") {
            ++stats.mu_parent;
        }
        for (const std::string& flag : draft.flags) {
            if (flag.starts_with(kMuMismatchFlagPrefix)) {
                ++stats.mu_flags;
            } else if (flag.starts_with(kLowQualityTperiFlagPrefix)) {
                ++stats.low_quality_flags;
            } else if (flag.starts_with(kNormalizationGuardFlagPrefix)) {
                ++stats.guard_flags;
            }
        }
        if (draft.state == generation::DraftState::Completed) {
            const generation::ElementProvenance* m0 =
                find_element(draft, "mean_anomaly_at_epoch_deg");
            if (m0 != nullptr) {
                if (m0->provenance_class ==
                    generation::ProvenanceClass::Derived) {
                    ++stats.tperi_derived_m0;
                } else if (m0->provenance_class ==
                           generation::ProvenanceClass::Generated) {
                    ++stats.generated_m0;
                }
            }
        }
    }
    return stats;
}

// ── Bounded diagnostic lists (contract §4.2): sorted by planet/hostname
// ascending, capped at 64, never silently truncated. The pipeline's
// canonical order (hostname ascending, planet ascending) already yields
// the required sorting for every list. ──────────────────────────────────────

struct SummaryLists {
    // reason-ascending (std::map order).
    std::vector<std::pair<std::string, std::size_t>> rejection_counts;
    // hostname-ascending (decision order), capped.
    std::vector<const generation::EligibilityRecord*> exclusions;
    bool exclusions_truncated{false};
    // (draft index, report), canonical draft order, capped.
    std::vector<std::pair<std::size_t, MuCrosscheckReport>> mu_mismatches;
    bool mu_mismatches_truncated{false};
    // (draft index, detail), canonical draft order, capped.
    std::vector<std::pair<std::size_t, std::string>> low_quality_tperi;
    bool low_quality_tperi_truncated{false};
};

SummaryLists compute_summary_lists(const RenderContext& ctx) {
    SummaryLists lists;

    std::map<std::string, std::size_t> rejection_tally;
    for (const catalog::Rejection& rejection : ctx.selection->rejections) {
        ++rejection_tally[rejection.reason];
    }
    for (const auto& [reason, count] : rejection_tally) {
        lists.rejection_counts.emplace_back(reason, count);
    }

    for (const generation::EligibilityRecord& record :
         ctx.eligibility->decisions) {
        if (record.decision == generation::EligibilityDecision::Excluded) {
            if (lists.exclusions.size() < kBoundedListCap) {
                lists.exclusions.push_back(&record);
            } else {
                lists.exclusions_truncated = true;
            }
        }
    }

    for (std::size_t i = 0; i < ctx.drafts->size(); ++i) {
        const MuCrosscheckReport& report = (*ctx.mu_reports)[i];
        if (report.flagged) {
            if (lists.mu_mismatches.size() < kBoundedListCap) {
                lists.mu_mismatches.emplace_back(i, report);
            } else {
                lists.mu_mismatches_truncated = true;
            }
        }
    }

    for (std::size_t i = 0; i < ctx.drafts->size(); ++i) {
        const generation::OrbitDraft& draft = (*ctx.drafts)[i];
        for (const std::string& flag : draft.flags) {
            if (flag.starts_with(kLowQualityTperiFlagPrefix)) {
                std::string detail = flag;
                if (flag.starts_with(kLowQualityTperiFlagDetailPrefix)) {
                    detail =
                        flag.substr(kLowQualityTperiFlagDetailPrefix.size());
                }
                if (lists.low_quality_tperi.size() < kBoundedListCap) {
                    lists.low_quality_tperi.emplace_back(i, detail);
                } else {
                    lists.low_quality_tperi_truncated = true;
                }
            }
        }
    }
    return lists;
}

std::string epoch_convention_text(const generation::GenerationConfig& config) {
    return std::format(
        "epoch_game_us = (t_BJD - {}) * 86400 * 1e6; all rows epoch_game_us "
        "= 0",
        config.epoch_anchor_bjd);
}

// ── JSON renderer (contract §4.3: normative key order) ──────────────────────

void append_observed_input_json(std::string& out,
                                const std::string& property,
                                const generation::ObservedValue& value,
                                bool first) {
    out += first ? "" : ",";
    out += "{\"property\":";
    out += json_quoted(property);
    out += ",\"state\":\"";
    out += value_state_text(value.state);
    out += "\",\"value\":";
    out += (value.state == generation::ValueState::Observed && value.value)
               ? format_double(*value.value)
               : std::string("null");
    out += ",\"unit\":";
    out += value.unit ? json_quoted(*value.unit) : std::string("null");
    out += ",\"uncertainty\":";
    out += value.uncertainty ? format_double(*value.uncertainty)
                             : std::string("null");
    out += ",\"note\":";
    out += json_quoted(value.note);
    out += "}";
}

// observed_inputs: st_mass first (host), then the six planet properties in
// observations.hpp declaration order (contract §4.3). Malformed/out-of-range
// inputs surface here — never silently skipped.
void append_observed_inputs_json(std::string& out, const RenderContext& ctx,
                                 const generation::OrbitDraft& draft) {
    const generation::HostInputs* host = find_host(*ctx.index, draft.system);
    const generation::PlanetInputs* planet =
        find_planet(*ctx.index, draft.system, draft.planet);
    bool first = true;
    if (host != nullptr) {
        append_observed_input_json(out, "st_mass", host->st_mass, first);
        first = false;
    }
    if (planet != nullptr) {
        const struct {
            const char* property;
            const generation::ObservedValue* value;
        } properties[] = {
            {"pl_orbper", &planet->pl_orbper},
            {"pl_orbsmax", &planet->pl_orbsmax},
            {"pl_orbeccen", &planet->pl_orbeccen},
            {"pl_orbtper", &planet->pl_orbtper},
            {"pl_orbincl", &planet->pl_orbincl},
            {"pl_bmasse", &planet->pl_bmasse},
        };
        for (const auto& property : properties) {
            append_observed_input_json(out, property.property, *property.value,
                                       first);
            first = false;
        }
    }
}

void append_mu_crosscheck_json(std::string& out,
                               const MuCrosscheckReport& report) {
    out += "{\"performed\":";
    out += report.performed ? "true" : "false";
    out += ",\"not_performed_reason\":";
    out += report.performed ? std::string("null")
                            : json_quoted(report.not_performed_reason);
    out += ",\"mu_relative_orbit_m3_s2\":";
    out += report.have_relative ? format_double(report.mu_relative_m3_s2)
                                : std::string("null");
    out += ",\"mu_parent_mass_m3_s2\":";
    out += report.have_parent ? format_double(report.mu_parent_m3_s2)
                              : std::string("null");
    out += ",\"relative_difference\":";
    out += report.have_difference ? format_double(report.relative_difference)
                                  : std::string("null");
    out += ",\"tolerance\":";
    out += format_double(report.tolerance);
    out += ",\"flagged\":";
    out += report.flagged ? "true" : "false";
    out += "}";
}

void append_draft_json(std::string& out, const RenderContext& ctx,
                       const generation::OrbitDraft& draft,
                       const MuCrosscheckReport& report) {
    out += "{\"planet\":";
    out += json_quoted(draft.planet);
    out += ",\"system\":";
    out += json_quoted(draft.system);
    out += ",\"state\":\"";
    out += generation::to_string(draft.state);
    out += "\",\"reason\":";
    out += json_quoted(draft.reason);

    // Elements: exactly 8 records in kElementKeys order for completed
    // drafts; EMPTY for uncompleted/blocked (no fabricated provenance for
    // missing data — contract §4.3).
    out += ",\"elements\":[";
    bool first = true;
    for (const char* key : generation::kElementKeys) {
        const generation::ElementProvenance* provenance =
            find_element(draft, key);
        if (provenance == nullptr) {
            continue; // non-completed drafts carry no element records
        }
        out += first ? "" : ",";
        first = false;
        out += "{\"key\":";
        out += json_quoted(key);
        out += ",\"value\":";
        out += element_value_text(key, draft);
        out += ",\"unit\":";
        out += json_quoted(element_unit_text(key));
        out += ",\"provenance\":\"";
        out += generation::to_string(provenance->provenance_class);
        out += "\",\"source_observation_key\":";
        out += provenance->source_observation_key
                   ? json_quoted(*provenance->source_observation_key)
                   : std::string("null");
        out += ",\"formula_id\":";
        out += provenance->formula_id ? json_quoted(*provenance->formula_id)
                                      : std::string("null");
        out += ",\"reference_frame\":\"";
        out += generation::to_string(provenance->reference_frame);
        out += "\",\"uncertainty\":";
        out += provenance->uncertainty
                   ? format_double(*provenance->uncertainty)
                   : std::string("null");
        out += ",\"uncertainty_kind\":";
        out += provenance->uncertainty_kind
                   ? json_quoted(*provenance->uncertainty_kind)
                   : std::string("null");
        out += ",\"assumption_note\":";
        out += provenance->assumption_note
                   ? json_quoted(*provenance->assumption_note)
                   : std::string("null");
        out += "}";
    }
    out += "]";

    out += ",\"mu_source\":\"";
    out += json_escape(draft.mu_source);
    out += "\",\"mu_crosscheck\":";
    append_mu_crosscheck_json(out, report);
    out += ",\"dominant_observation_key\":";
    out += json_quoted(draft.dominant_observation_key);
    out += ",\"flags\":[";
    bool flags_first = true;
    for (const std::string& flag : draft.flags) {
        out += flags_first ? "" : ",";
        flags_first = false;
        out += json_quoted(flag);
    }
    out += "],\"derived_value_notes\":[";
    bool notes_first = true;
    for (const std::string& note : draft.derived_value_notes) {
        out += notes_first ? "" : ",";
        notes_first = false;
        out += json_quoted(note);
    }
    out += "],\"run_context\":";
    out += json_quoted(draft.run_context);
    out += ",\"observed_inputs\":[";
    append_observed_inputs_json(out, ctx, draft);
    out += "]}";
}

std::string render_json(const RenderContext& ctx, const SummaryLists& lists,
                        const DraftStats& stats) {
    const generation::GenerationConfig& config = *ctx.config;
    std::string out;

    // Top-level identity (normative key order, contract §4.3).
    out += "{\"schema_version\":";
    out += json_quoted(kSchemaVersion);
    out += ",\"mode\":";
    out += json_quoted(to_string(ctx.mode));

    out += ",\"run\":{";
    out += "\"generator_key\":";
    out += json_quoted(config.generator_key);
    out += ",\"algorithm_version\":";
    out += json_quoted(config.algorithm_version);
    out += ",\"eligibility_policy_version\":";
    out += json_quoted(config.eligibility_policy_version);
    out += ",\"seed\":";
    out += std::format("{}", ctx.seed);
    out += ",\"config_identity\":";
    out += json_quoted(config.config_identity());
    out += ",\"epoch_anchor_bjd\":";
    out += format_double(config.epoch_anchor_bjd);
    out += ",\"input_mode\":";
    out += json_quoted(to_string(ctx.input_mode));
    out += ",\"input_sha256\":";
    out += json_quoted(ctx.input_sha256);
    out += ",\"input_bytes\":";
    out += std::format("{}", ctx.input_bytes);
    out += ",\"selection_target_systems\":";
    out += std::format("{}", ctx.selection_target);
    out += "}";

    out += ",\"selection\":{";
    out += "\"systems_selected\":";
    out += std::format("{}", ctx.selection->systems.size());
    out += ",\"rejections_total\":";
    out += std::format("{}", ctx.selection->rejections.size());
    out += ",\"rejection_counts\":[";
    bool first = true;
    for (const auto& [reason, count] : lists.rejection_counts) {
        out += first ? "" : ",";
        first = false;
        out += "{\"reason\":";
        out += json_quoted(reason);
        out += ",\"count\":";
        out += std::format("{}", count);
        out += "}";
    }
    out += "]}";

    const std::size_t hosts_excluded =
        ctx.eligibility->decisions.size() -
        ctx.eligibility->eligible_hostnames.size();
    out += ",\"eligibility\":{";
    out += "\"hosts_evaluated\":";
    out += std::format("{}", ctx.eligibility->decisions.size());
    out += ",\"hosts_eligible\":";
    out += std::format("{}", ctx.eligibility->eligible_hostnames.size());
    out += ",\"hosts_excluded\":";
    out += std::format("{}", hosts_excluded);
    out += ",\"exclusions\":[";
    first = true;
    for (const generation::EligibilityRecord* record : lists.exclusions) {
        out += first ? "" : ",";
        first = false;
        out += "{\"hostname\":";
        out += json_quoted(record->hostname);
        out += ",\"reason_code\":";
        out += json_quoted(record->reason_code);
        out += ",\"reason_detail\":";
        out += json_quoted(record->reason_detail);
        out += "}";
    }
    out += "],\"exclusions_truncated\":";
    out += lists.exclusions_truncated ? "true" : "false";
    out += "}";

    out += ",\"drafts_summary\":{";
    out += "\"drafts_total\":";
    out += std::format("{}", stats.total);
    out += ",\"completed\":";
    out += std::format("{}", stats.completed);
    out += ",\"uncompleted\":";
    out += std::format("{}", stats.uncompleted);
    out += ",\"blocked\":";
    out += std::format("{}", stats.blocked);
    out += ",\"mu_from_relative_orbit\":";
    out += std::format("{}", stats.mu_relative);
    out += ",\"mu_from_parent_mass\":";
    out += std::format("{}", stats.mu_parent);
    out += ",\"flags_mu_crosscheck_mismatch\":";
    out += std::format("{}", stats.mu_flags);
    out += ",\"flags_low_quality_tperi\":";
    out += std::format("{}", stats.low_quality_flags);
    out += ",\"flags_normalization_guard\":";
    out += std::format("{}", stats.guard_flags);
    out += ",\"phase_anchors\":{";
    out += "\"tperi_derived_m0\":";
    out += std::format("{}", stats.tperi_derived_m0);
    out += ",\"generated_m0\":";
    out += std::format("{}", stats.generated_m0);
    out += ",\"low_quality_tperi\":";
    out += std::format("{}", stats.low_quality_flags);
    out += "},\"mu_mismatches\":[";
    first = true;
    for (const auto& [index, report] : lists.mu_mismatches) {
        const generation::OrbitDraft& draft = (*ctx.drafts)[index];
        out += first ? "" : ",";
        first = false;
        out += "{\"planet\":";
        out += json_quoted(draft.planet);
        out += ",\"system\":";
        out += json_quoted(draft.system);
        out += ",\"relative_difference\":";
        out += format_double(report.relative_difference);
        out += ",\"tolerance\":";
        out += format_double(report.tolerance);
        out += ",\"mu_selected_m3_s2\":";
        out += format_double(draft.mu_m3_s2);
        out += ",\"mu_source\":";
        out += json_quoted(draft.mu_source);
        out += "}";
    }
    out += "],\"mu_mismatches_truncated\":";
    out += lists.mu_mismatches_truncated ? "true" : "false";
    out += ",\"low_quality_tperi\":[";
    first = true;
    for (const auto& [index, detail] : lists.low_quality_tperi) {
        const generation::OrbitDraft& draft = (*ctx.drafts)[index];
        out += first ? "" : ",";
        first = false;
        out += "{\"planet\":";
        out += json_quoted(draft.planet);
        out += ",\"system\":";
        out += json_quoted(draft.system);
        out += ",\"detail\":";
        out += json_quoted(detail);
        out += "}";
    }
    out += "],\"low_quality_tperi_truncated\":";
    out += lists.low_quality_tperi_truncated ? "true" : "false";
    out += ",\"epoch_convention\":";
    out += json_quoted(epoch_convention_text(config));
    out += "},\"drafts\":[";
    first = true;
    for (std::size_t index : ctx.scope_indices) {
        out += first ? "" : ",";
        first = false;
        append_draft_json(out, ctx, (*ctx.drafts)[index],
                          (*ctx.mu_reports)[index]);
    }
    out += "]}";
    out += "\n";
    return out;
}

// ── Text renderer (contract §4.5: same data, same ordering, human-readable;
// absent optionals render as "-"; no timestamps, no paths) ───────────────────

void append_text_observed_inputs(std::string& out, const RenderContext& ctx,
                                 const generation::OrbitDraft& draft) {
    const generation::HostInputs* host = find_host(*ctx.index, draft.system);
    const generation::PlanetInputs* planet =
        find_planet(*ctx.index, draft.system, draft.planet);
    auto append_one = [&out](std::string_view property,
                             const generation::ObservedValue& value) {
        out += std::format(
            "    {} | state={} | value={} | unit={} | uncertainty={} | "
            "note={}\n",
            property, value_state_text(value.state),
            (value.state == generation::ValueState::Observed && value.value)
                ? format_double(*value.value)
                : std::string("-"),
            value.unit ? *value.unit : std::string("-"),
            value.uncertainty ? format_double(*value.uncertainty)
                              : std::string("-"),
            value.note.empty() ? std::string("-") : value.note);
    };
    if (host != nullptr) {
        append_one("st_mass", host->st_mass);
    }
    if (planet != nullptr) {
        append_one("pl_orbper", planet->pl_orbper);
        append_one("pl_orbsmax", planet->pl_orbsmax);
        append_one("pl_orbeccen", planet->pl_orbeccen);
        append_one("pl_orbtper", planet->pl_orbtper);
        append_one("pl_orbincl", planet->pl_orbincl);
        append_one("pl_bmasse", planet->pl_bmasse);
    }
}

void append_draft_text(std::string& out, const RenderContext& ctx,
                       const generation::OrbitDraft& draft,
                       const MuCrosscheckReport& report,
                       std::size_t position, std::size_t total) {
    out += std::format("draft {}/{}:\n", position, total);
    out += std::format("  planet: {}\n", draft.planet);
    out += std::format("  system: {}\n", draft.system);
    out += std::format("  state: {}\n", generation::to_string(draft.state));
    out += std::format("  reason: {}\n",
                       draft.reason.empty() ? std::string("-") : draft.reason);

    out += "  elements:\n";
    if (draft.elements.empty()) {
        out += "    (none — no fabricated provenance for missing data)\n";
    }
    for (const char* key : generation::kElementKeys) {
        const generation::ElementProvenance* provenance =
            find_element(draft, key);
        if (provenance == nullptr) {
            continue;
        }
        out += std::format(
            "    {} | value={} | unit={} | provenance={} | reference_frame="
            "{} | source_observation_key={} | formula_id={} | uncertainty={} "
            "| uncertainty_kind={} | assumption_note={}\n",
            key, element_value_text(key, draft), element_unit_text(key),
            generation::to_string(provenance->provenance_class),
            generation::to_string(provenance->reference_frame),
            provenance->source_observation_key
                ? *provenance->source_observation_key
                : std::string("-"),
            provenance->formula_id ? *provenance->formula_id
                                   : std::string("-"),
            provenance->uncertainty ? format_double(*provenance->uncertainty)
                                    : std::string("-"),
            provenance->uncertainty_kind
                ? *provenance->uncertainty_kind
                : std::string("-"),
            provenance->assumption_note
                ? *provenance->assumption_note
                : std::string("-"));
    }

    out += std::format("  mu_source: {}\n",
                       draft.mu_source.empty() ? std::string("-")
                                               : draft.mu_source);
    out += std::format(
        "  mu_crosscheck: performed={} | not_performed_reason={} | "
        "mu_relative_orbit_m3_s2={} | mu_parent_mass_m3_s2={} | "
        "relative_difference={} | tolerance={} | flagged={}\n",
        report.performed ? "true" : "false",
        report.performed ? std::string("-") : report.not_performed_reason,
        report.have_relative ? format_double(report.mu_relative_m3_s2)
                             : std::string("-"),
        report.have_parent ? format_double(report.mu_parent_m3_s2)
                           : std::string("-"),
        report.have_difference ? format_double(report.relative_difference)
                               : std::string("-"),
        format_double(report.tolerance),
        report.flagged ? "true" : "false");
    out += std::format("  dominant_observation_key: {}\n",
                       draft.dominant_observation_key.empty()
                           ? std::string("-")
                           : draft.dominant_observation_key);
    out += "  flags:\n";
    if (draft.flags.empty()) {
        out += "    (none)\n";
    }
    for (const std::string& flag : draft.flags) {
        out += std::format("    {}\n", flag);
    }
    out += "  derived_value_notes:\n";
    if (draft.derived_value_notes.empty()) {
        out += "    (none)\n";
    }
    for (const std::string& note : draft.derived_value_notes) {
        out += std::format("    {}\n", note);
    }
    out += std::format("  run_context: {}\n", draft.run_context);
    out += "  observed_inputs:\n";
    append_text_observed_inputs(out, ctx, draft);
}

std::string render_text(const RenderContext& ctx, const SummaryLists& lists,
                        const DraftStats& stats) {
    const generation::GenerationConfig& config = *ctx.config;
    std::string out;

    out += std::format("kepler1007-orbit-preview  schema={}  mode={}\n",
                       kSchemaVersion, to_string(ctx.mode));
    out += std::format(
        "input: mode={} sha256={} bytes={} selection_target={}\n",
        to_string(ctx.input_mode), ctx.input_sha256, ctx.input_bytes,
        ctx.selection_target);
    out += std::format(
        "run: generator_key={} algorithm_version={} "
        "eligibility_policy_version={} seed={} config_identity={} "
        "epoch_anchor_bjd={}\n",
        config.generator_key, config.algorithm_version,
        config.eligibility_policy_version, ctx.seed, config.config_identity(),
        format_double(config.epoch_anchor_bjd));

    out += std::format("selection: systems_selected={} rejections_total={}\n",
                       ctx.selection->systems.size(),
                       ctx.selection->rejections.size());
    out += "rejection_counts:\n";
    if (lists.rejection_counts.empty()) {
        out += "  (none)\n";
    }
    for (const auto& [reason, count] : lists.rejection_counts) {
        out += std::format("  {} = {}\n", reason, count);
    }

    const std::size_t hosts_excluded =
        ctx.eligibility->decisions.size() -
        ctx.eligibility->eligible_hostnames.size();
    out += std::format(
        "eligibility: hosts_evaluated={} hosts_eligible={} "
        "hosts_excluded={}\n",
        ctx.eligibility->decisions.size(),
        ctx.eligibility->eligible_hostnames.size(), hosts_excluded);
    out += "exclusions:\n";
    if (lists.exclusions.empty()) {
        out += "  (none)\n";
    }
    for (const generation::EligibilityRecord* record : lists.exclusions) {
        out += std::format("  {} | {} | {}\n", record->hostname,
                           record->reason_code, record->reason_detail);
    }
    if (lists.exclusions_truncated) {
        out += "  (truncated — bounded diagnostic list)\n";
    }

    out += std::format(
        "drafts: total={} completed={} uncompleted={} blocked={}\n",
        stats.total, stats.completed, stats.uncompleted, stats.blocked);
    out += std::format(
        "mu_sources: derived_from_relative_orbit={} "
        "derived_from_parent_mass={}\n",
        stats.mu_relative, stats.mu_parent);
    out += std::format(
        "flags: mu_crosscheck_mismatch={} low_quality_tperi={} "
        "normalization_guard={}\n",
        stats.mu_flags, stats.low_quality_flags, stats.guard_flags);
    out += std::format(
        "phase_anchors: tperi_derived_m0={} generated_m0={} "
        "low_quality_tperi={}\n",
        stats.tperi_derived_m0, stats.generated_m0, stats.low_quality_flags);
    out += std::format("epoch_convention: {}\n",
                       epoch_convention_text(config));

    out += std::format("mu_mismatches: ({} of {} listed)\n",
                       lists.mu_mismatches.size(), stats.mu_flags);
    if (lists.mu_mismatches.empty()) {
        out += "  (none)\n";
    }
    for (const auto& [index, report] : lists.mu_mismatches) {
        const generation::OrbitDraft& draft = (*ctx.drafts)[index];
        out += std::format(
            "  {} | system={} | relative_difference={} | tolerance={} | "
            "mu_selected_m3_s2={} | mu_source={}\n",
            draft.planet, draft.system, format_double(report.relative_difference),
            format_double(report.tolerance), format_double(draft.mu_m3_s2),
            draft.mu_source);
    }
    if (lists.mu_mismatches_truncated) {
        out += "  (truncated — bounded diagnostic list)\n";
    }

    out += std::format("low_quality_tperi: ({} of {} listed)\n",
                       lists.low_quality_tperi.size(), stats.low_quality_flags);
    if (lists.low_quality_tperi.empty()) {
        out += "  (none)\n";
    }
    for (const auto& [index, detail] : lists.low_quality_tperi) {
        const generation::OrbitDraft& draft = (*ctx.drafts)[index];
        out += std::format("  {} | system={} | {}\n", draft.planet,
                           draft.system, detail);
    }
    if (lists.low_quality_tperi_truncated) {
        out += "  (truncated — bounded diagnostic list)\n";
    }

    if (ctx.mode != Mode::Summary) {
        out += std::format("drafts_in_scope: {}\n", ctx.scope_indices.size());
        std::size_t position = 0;
        for (std::size_t index : ctx.scope_indices) {
            ++position;
            append_draft_text(out, ctx, (*ctx.drafts)[index],
                              (*ctx.mu_reports)[index], position,
                              ctx.scope_indices.size());
        }
    }
    return out;
}

// ── Identifier resolution helpers (contract §3) ─────────────────────────────

// First rejection whose affected host class is `hostname` (deterministic
// vector order). parse_snapshot_csv hard-fails on empty hostname/pl_name,
// so every recorded rejection with a hostname is class-level (R2–R7);
// row-level R1 rejections are unreachable through this CLI.
const catalog::Rejection* find_host_rejection(
    const catalog::SelectionResult& selection, const std::string& hostname) {
    for (const catalog::Rejection& rejection : selection.rejections) {
        if (rejection.hostname == hostname) {
            return &rejection;
        }
    }
    return nullptr;
}

bool is_selected(const catalog::SelectionResult& selection,
                 const std::string& hostname) {
    for (const catalog::SelectedSystem& system : selection.systems) {
        if (system.hostname == hostname) {
            return true;
        }
    }
    return false;
}

// Distinct non-empty hostname classes in the raw snapshot (the identity
// model's class set). The parser guarantees non-empty hostnames, so this
// is the set of all distinct hostname values.
std::set<std::string> host_classes_of(const catalog::Snapshot& snapshot) {
    const int hostname_col = catalog::column_index(snapshot, "hostname");
    std::set<std::string> classes;
    if (hostname_col < 0) {
        return classes; // unreachable: header validated
    }
    for (const std::vector<std::string>& row : snapshot.rows) {
        const std::string& hostname =
            row[static_cast<std::size_t>(hostname_col)];
        if (!hostname.empty()) {
            classes.insert(hostname);
        }
    }
    return classes;
}

} // namespace

// ── Option parsing (contract §3: fail closed, exit 2 on any violation) ─────

ParseResult parse_options(const std::vector<std::string>& args) {
    ParseResult result;

    // --help short-circuits: usage text, exit 0, regardless of other
    // arguments.
    for (const std::string& arg : args) {
        if (arg == "--help") {
            result.ok = true;
            result.help = true;
            result.exit_code = ExitCode::Success;
            return result;
        }
    }

    Options& options = result.options;
    std::set<std::string> seen;
    auto fail = [&result](std::string detail) {
        result.ok = false;
        result.help = false;
        result.exit_code = ExitCode::Usage;
        result.error = std::move(detail);
        return result;
    };
    auto take_value = [&](const std::string& name, std::size_t& i,
                          const std::vector<std::string>& argv,
                          std::string& target) -> bool {
        if (i + 1 >= argv.size()) {
            result.error = std::format(
                "option '{}' requires a value (see --help)", name);
            result.ok = false;
            result.exit_code = ExitCode::Usage;
            return false;
        }
        ++i;
        const std::string& value = argv[i];
        if (value.empty()) {
            result.error = std::format(
                "option '{}' requires a non-empty value (see --help)", name);
            result.ok = false;
            result.exit_code = ExitCode::Usage;
            return false;
        }
        target = value;
        return true;
    };
    auto mark_seen = [&](const std::string& name) -> bool {
        if (!seen.insert(name).second) {
            result.error = std::format(
                "option '{}' given more than once (conflicting options)",
                name);
            result.ok = false;
            result.exit_code = ExitCode::Usage;
            return false;
        }
        return true;
    };

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (!arg.starts_with("--")) {
            return fail(std::format(
                "unknown option '{}' (options use the --name form; see "
                "--help)",
                arg));
        }
        if (arg == "--snapshot" || arg == "--fixture" ||
            arg == "--system" || arg == "--planet" || arg == "--format" ||
            arg == "--output" || arg == "--seed") {
            if (!mark_seen(arg)) {
                return result;
            }
            std::string value;
            if (!take_value(arg, i, args, value)) {
                return result;
            }
            if (arg == "--snapshot") {
                options.snapshot_path = value;
            } else if (arg == "--fixture") {
                options.fixture_path = value;
            } else if (arg == "--system") {
                options.system = value;
            } else if (arg == "--planet") {
                options.planet = value;
            } else if (arg == "--format") {
                options.format = value;
            } else if (arg == "--output") {
                options.output_path = value;
            } else if (arg == "--seed") {
                std::uint64_t seed = 0;
                const char* first = value.data();
                const char* last = value.data() + value.size();
                const std::from_chars_result parsed =
                    std::from_chars(first, last, seed);
                if (parsed.ec != std::errc{} || parsed.ptr != last) {
                    return fail(std::format(
                        "option '--seed' requires a non-negative integer in "
                        "uint64 range, got '{}'",
                        value));
                }
                options.seed = seed;
            }
        } else if (arg == "--force") {
            if (!mark_seen(arg)) {
                return result;
            }
            options.force = true;
        } else {
            return fail(std::format(
                "unknown option '{}' (options use the --name form; see "
                "--help)",
                arg));
        }
    }

    // Cross-option contract (contract §3: every violation names the
    // offending option).
    if (!options.snapshot_path.empty() && !options.fixture_path.empty()) {
        return fail("options '--snapshot' and '--fixture' are mutually "
                    "exclusive (exactly one input is required)");
    }
    if (options.snapshot_path.empty() && options.fixture_path.empty()) {
        return fail("exactly one input option is required: '--snapshot "
                    "PATH' (pinned K1007-004 snapshot) or '--fixture PATH' "
                    "(explicit offline fixture)");
    }
    if (!options.system.empty() && !options.planet.empty()) {
        return fail("options '--system' and '--planet' are mutually "
                    "exclusive (at most one selection)");
    }
    if (options.format != "text" && options.format != "json") {
        return fail(std::format("unknown '--format' value '{}' (expected "
                                "text or json)",
                                options.format));
    }
    if (options.force && options.output_path.empty()) {
        return fail("option '--force' requires '--output'");
    }

    result.ok = true;
    result.exit_code = ExitCode::Success;
    return result;
}

// ── Preview execution ───────────────────────────────────────────────────────

PreviewResult run_preview(const Options& options) {
    PreviewResult result; // ok=false, exit_code=Usage by default
    auto fail = [&result](ExitCode code, std::string detail) {
        result.ok = false;
        result.exit_code = code;
        result.error = std::move(detail);
        return result;
    };

    // 1) Read the input (binary; the protected artifact is only ever
    // opened for reading, contract §2.1).
    const std::string input_path = options.input_path();
    std::ifstream in(input_path, std::ios::binary);
    if (!in) {
        return fail(ExitCode::Input,
                    std::format("cannot open input file '{}'", input_path));
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) {
        return fail(ExitCode::Input,
                    std::format("cannot read input file '{}'", input_path));
    }
    const std::string text = buffer.str();

    // 2) Pinned artifact identity (contract §2.1): hash the actual file
    // bytes before any parsing; expected-vs-actual on mismatch.
    const std::string input_sha256 = catalog::Sha256::hex_of(text);
    if (options.input_mode() == InputMode::PinnedSnapshot) {
        if (text.size() != kPinnedSnapshotBytes) {
            return fail(
                ExitCode::Input,
                std::format(
                    "snapshot identity mismatch: expected {} bytes, got {} "
                    "(--snapshot requires the pinned K1007-004 artifact)",
                    kPinnedSnapshotBytes, text.size()));
        }
        if (input_sha256 != kPinnedSnapshotSha256) {
            return fail(
                ExitCode::Input,
                std::format(
                    "snapshot identity mismatch: expected sha256 {}, got {} "
                    "(--snapshot requires the pinned K1007-004 artifact)",
                    kPinnedSnapshotSha256, input_sha256));
        }
    }

    // 3) Strict parse against the pinned 73-column contract (contract
    // §2.3). The row-count pre-check is skipped: in pinned mode the byte +
    // sha256 identity already fixes the row count; a fixture is
    // caller-authoritative (contract §2).
    catalog::Snapshot snapshot;
    std::string error;
    if (!catalog::parse_snapshot_csv(text, catalog::kSnapshotColumns(), -1,
                                     snapshot, error)) {
        return fail(ExitCode::Input,
                    "snapshot contract violation: " + error);
    }

    // 4) Selection target (contract §2/§2.2): pinned mode = 101; fixture
    // mode targets every host class present — slot 0 (reserved Kepler-1007)
    // plus one slot per other distinct non-empty hostname class.
    const std::set<std::string> host_classes = host_classes_of(snapshot);
    std::size_t selection_target = kPinnedSelectionTarget;
    if (options.input_mode() == InputMode::Fixture) {
        std::size_t other_classes = 0;
        for (const std::string& hostname : host_classes) {
            if (hostname != catalog::kReservedHostname) {
                ++other_classes;
            }
        }
        selection_target = 1 + other_classes;
    }

    const catalog::SelectionResult selection =
        catalog::select_systems(snapshot, selection_target);

    // 5) Identifier resolution (contract §3). Rejection reasons are
    // reported whether selection otherwise succeeded or failed closed;
    // unknown identifiers fail closed with exit 2; a selection failure that
    // is not attributable to the requested identifier is an input failure
    // (exit 3).
    std::string resolved_system;
    std::string resolved_planet;
    if (options.mode() == Mode::System) {
        const std::string& hostname = options.system;
        if (host_classes.count(hostname) == 0) {
            return fail(ExitCode::Usage,
                        std::format("unknown system '{}': not a hostname "
                                    "class in the input",
                                    hostname));
        }
        if (const catalog::Rejection* rejection =
                find_host_rejection(selection, hostname)) {
            return fail(ExitCode::Usage,
                        std::format(
                            "'{}': selection rejection '{}' ({})", hostname,
                            rejection->reason, rejection->detail));
        }
        if (!selection.ok) {
            return fail(ExitCode::Input,
                        "selection failed: " + selection.error);
        }
        if (!is_selected(selection, hostname)) {
            return fail(ExitCode::Usage,
                        std::format(
                            "'{}': not selected (budget) — the selection "
                            "target was exhausted before this class",
                            hostname));
        }
        resolved_system = hostname;
    } else if (options.mode() == Mode::Planet) {
        const std::string& planet = options.planet;
        const int hostname_col = catalog::column_index(snapshot, "hostname");
        const int pl_name_col = catalog::column_index(snapshot, "pl_name");
        std::string planet_host;
        bool found = false;
        for (const std::vector<std::string>& row : snapshot.rows) {
            if (row[static_cast<std::size_t>(pl_name_col)] == planet) {
                planet_host = row[static_cast<std::size_t>(hostname_col)];
                found = true;
                break;
            }
        }
        if (!found) {
            return fail(ExitCode::Usage,
                        std::format("unknown planet '{}': no such pl_name "
                                    "in the input",
                                    planet));
        }
        // The parser guarantees a non-empty hostname on every row.
        if (const catalog::Rejection* rejection =
                find_host_rejection(selection, planet_host)) {
            return fail(ExitCode::Usage,
                        std::format(
                            "host '{}' of planet '{}': selection rejection "
                            "'{}' ({})",
                            planet_host, planet, rejection->reason,
                            rejection->detail));
        }
        if (!selection.ok) {
            return fail(ExitCode::Input,
                        "selection failed: " + selection.error);
        }
        if (!is_selected(selection, planet_host)) {
            return fail(ExitCode::Usage,
                        std::format(
                            "host '{}' of planet '{}': not selected "
                            "(budget)",
                            planet_host, planet));
        }
        resolved_system = planet_host;
        resolved_planet = planet;
    }
    if (!selection.ok) {
        // Summary mode with a failed-closed selection: input failure.
        return fail(ExitCode::Input, "selection failed: " + selection.error);
    }

    // 6) Offline input adapter (contract §1: pure core only).
    generation::GenerationInputs inputs;
    if (!generation::build_generation_inputs(snapshot, selection,
                                             seeded_unit_constants(), inputs,
                                             error)) {
        return fail(ExitCode::Pipeline,
                    "input adapter failed: " + error);
    }

    // 7) Pinned default v1 configuration (contract §3: no policy knob is
    // overridable). Validate fail-closed even though the defaults are
    // known-good (any failure is a defect, exit 4).
    generation::GenerationConfig config;
    if (!config.validate(error)) {
        return fail(ExitCode::Pipeline,
                    "pinned generation config invalid (defect): " + error);
    }

    // 8) Eligibility + completion over the eligible hosts (pure).
    const generation::EligibilityResult eligibility =
        generation::evaluate_eligibility(inputs.hosts, config);
    const generation::GenerationConstants constants =
        seeded_generation_constants();
    const std::vector<generation::OrbitDraft> drafts =
        generation::complete_observed_orbits(inputs, eligibility, config,
                                             constants, options.seed);

    // 9) μ cross-check recompute for every draft (contract §4.4).
    const InputIndex index = build_input_index(inputs);
    std::vector<MuCrosscheckReport> mu_reports;
    mu_reports.reserve(drafts.size());
    for (const generation::OrbitDraft& draft : drafts) {
        mu_reports.push_back(report_mu_crosscheck(
            draft, find_host(index, draft.system),
            find_planet(index, draft.system, draft.planet), constants,
            config));
    }

    // 10) Scope resolution (contract §4.1): summary mode never dumps all
    // systems; selection modes carry the requested drafts in canonical
    // order. A selected-but-eligibility-excluded host previews
    // successfully with zero drafts (exclusions are a reportable outcome,
    // not a CLI error).
    RenderContext ctx;
    ctx.mode = options.mode();
    ctx.seed = options.seed;
    ctx.input_mode = options.input_mode();
    ctx.input_sha256 = input_sha256;
    ctx.input_bytes = text.size();
    ctx.selection_target = selection_target;
    ctx.selection = &selection;
    ctx.config = &config;
    ctx.eligibility = &eligibility;
    ctx.drafts = &drafts;
    ctx.mu_reports = &mu_reports;
    ctx.index = &index;
    if (options.mode() == Mode::System) {
        for (std::size_t i = 0; i < drafts.size(); ++i) {
            if (drafts[i].system == resolved_system) {
                ctx.scope_indices.push_back(i);
            }
        }
    } else if (options.mode() == Mode::Planet) {
        for (std::size_t i = 0; i < drafts.size(); ++i) {
            if (drafts[i].planet == resolved_planet) {
                ctx.scope_indices.push_back(i);
            }
        }
    }

    // 11) Render (contract §4.3/§4.5; deterministic payload — no clock,
    // no paths, no locale).
    const SummaryLists lists = compute_summary_lists(ctx);
    const DraftStats stats = compute_draft_stats(ctx);
    result.payload = options.format == "json"
                         ? render_json(ctx, lists, stats)
                         : render_text(ctx, lists, stats);
    result.ok = true;
    result.exit_code = ExitCode::Success;
    result.error.clear();
    return result;
}

// ── Output file safety (contract §7) ────────────────────────────────────────

ExitCode check_output_target(const Options& options, std::string& error_out) {
    const std::string& output_path = options.output_path;
    if (output_path.empty()) {
        // parse_options rejects empty --output values; defensive only.
        error_out = "option '--output' requires a non-empty path";
        return ExitCode::Usage;
    }

    std::error_code ec;
    // Identity against the protected input: compare canonicalized paths
    // (weakly_canonical resolves relative paths and symlinks as far as the
    // filesystem allows for not-yet-existing targets).
    std::filesystem::path canonical_output =
        std::filesystem::weakly_canonical(
            std::filesystem::path(output_path), ec);
    if (ec) {
        canonical_output = std::filesystem::absolute(
            std::filesystem::path(output_path));
    }
    std::error_code ec2;
    std::filesystem::path canonical_input =
        std::filesystem::weakly_canonical(
            std::filesystem::path(options.input_path()), ec2);
    if (ec2) {
        canonical_input =
            std::filesystem::absolute(std::filesystem::path(options.input_path()));
    }
    if (canonical_output == canonical_input) {
        error_out = "output path is identical to the protected input file "
                    "(the input is never overwritten)";
        return ExitCode::Output;
    }

    // Existing target (symlink-aware: a broken symlink still counts as
    // existing and is refused).
    const std::filesystem::file_status target_status =
        std::filesystem::symlink_status(std::filesystem::path(output_path), ec);
    if (!ec && std::filesystem::exists(target_status)) {
        if (std::filesystem::is_directory(target_status)) {
            error_out = "output path is an existing directory";
            return ExitCode::Output;
        }
        if (!options.force) {
            error_out = "output file exists; use --force to overwrite";
            return ExitCode::Output;
        }
        // --force overwrites an existing regular file only.
        if (!std::filesystem::is_regular_file(target_status)) {
            error_out =
                "output path exists and is not a regular file (only regular "
                "files may be overwritten)";
            return ExitCode::Output;
        }
    }

    // Parent directory must exist (no implicit directory creation).
    const std::filesystem::path parent =
        std::filesystem::path(output_path).parent_path();
    if (!parent.empty()) {
        const std::filesystem::file_status parent_status =
            std::filesystem::status(parent, ec);
        if (ec || !std::filesystem::exists(parent_status)) {
            error_out = std::format(
                "parent directory does not exist: '{}' (no implicit "
                "directory creation)",
                parent.string());
            return ExitCode::Output;
        }
        if (!std::filesystem::is_directory(parent_status)) {
            error_out = std::format(
                "output parent is not a directory: '{}'", parent.string());
            return ExitCode::Output;
        }
    }

    error_out.clear();
    return ExitCode::Success;
}

ExitCode write_output_file(const std::string& path, std::string_view payload,
                           std::string& error_out) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        error_out = std::format("cannot open output file '{}': {}", path,
                                std::strerror(errno));
        return ExitCode::Output;
    }
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    out.flush();
    if (!out) {
        error_out = std::format("cannot write output file '{}': {}", path,
                                std::strerror(errno));
        return ExitCode::Output;
    }
    out.close();
    if (!out) {
        error_out = std::format("cannot close output file '{}': {}", path,
                                std::strerror(errno));
        return ExitCode::Output;
    }
    error_out.clear();
    return ExitCode::Success;
}

} // namespace kepler::preview