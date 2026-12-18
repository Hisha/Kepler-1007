// K1007-007: canonical text serialization implementation. See canonical.hpp
// for the contract. Pure: no I/O, no locale-sensitive formatting.

#include "generation/canonical.hpp"

#include <format>
#include <optional>

namespace kepler::generation {
namespace {

std::string render_opt_double(const std::optional<double>& value) {
    return value ? std::format("{}", *value) : std::string("<none>");
}

template <typename T>
std::string render_opt(const std::optional<T>& value) {
    return value ? escape_identity(*value) : std::string("<none>");
}

} // namespace

std::string escape_identity(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        const auto uc = static_cast<unsigned char>(c);
        if (c == '\\') {
            out += "\\\\";
        } else if (uc < 0x20 || uc >= 0x7F) {
            out += std::format("\\x{:02X}", uc);
        } else {
            out += c;
        }
    }
    return out;
}

std::string canonical_text(const EligibilityRecord& record) {
    return std::format(
        "eligibility|hostname={}|decision={}|reason_code={}|reason_detail={}"
        "|basis_keys={}|basis_hash={}|policy_version={}\n",
        escape_identity(record.hostname),
        record.decision == EligibilityDecision::Eligible ? "eligible"
                                                         : "excluded",
        record.reason_code, escape_identity(record.reason_detail),
        [&] {
            std::string joined;
            for (std::size_t i = 0; i < record.basis_keys.size(); ++i) {
                if (i != 0) {
                    joined += ';';
                }
                joined += escape_identity(record.basis_keys[i]);
            }
            return joined.empty() ? std::string("<none>") : joined;
        }(),
        record.basis_hash, escape_identity(record.policy_version));
}

std::string canonical_text(const EligibilityResult& result) {
    std::string text;
    text += std::format("eligibility-result|records={}|eligible={}\n",
                        result.decisions.size(),
                        result.eligible_hostnames.size());
    for (const EligibilityRecord& record : result.decisions) {
        text += canonical_text(record);
    }
    return text;
}

std::string canonical_text(const OrbitDraft& draft) {
    std::string text;
    text += std::format(
        "draft|planet={}|system={}|state={}|reason={}\n",
        escape_identity(draft.planet), escape_identity(draft.system),
        to_string(draft.state), escape_identity(draft.reason));
    text += std::format(
        "values|semi_major_axis_m={}|eccentricity={}|inclination_deg={}"
        "|lon_asc_node_deg={}|arg_periapsis_deg={}"
        "|mean_anomaly_at_epoch_deg={}|epoch_game_us={}|mu_m3_s2={}"
        "|mu_source={}\n",
        draft.semi_major_axis_m, draft.eccentricity, draft.inclination_deg,
        draft.lon_asc_node_deg, draft.arg_periapsis_deg,
        draft.mean_anomaly_at_epoch_deg, draft.epoch_game_us, draft.mu_m3_s2,
        escape_identity(draft.mu_source));
    for (const ElementProvenance& provenance : draft.elements) {
        text += std::format(
            "element|element_key={}|class={}|source={}|formula={}|frame={}"
            "|assumption={}|uncertainty={}|uncertainty_kind={}\n",
            provenance.element_key, to_string(provenance.provenance_class),
            render_opt(provenance.source_observation_key),
            render_opt(provenance.formula_id),
            to_string(provenance.reference_frame),
            render_opt(provenance.assumption_note),
            render_opt_double(provenance.uncertainty),
            render_opt(provenance.uncertainty_kind));
    }
    text += std::format("context|dominant_observation_key={}|run_context={}\n",
                        escape_identity(draft.dominant_observation_key),
                        escape_identity(draft.run_context));
    for (const std::string& flag : draft.flags) {
        text += std::format("flag|{}\n", escape_identity(flag));
    }
    for (const std::string& note : draft.derived_value_notes) {
        text += std::format("note|{}\n", escape_identity(note));
    }
    return text;
}

std::string canonical_text(const std::vector<OrbitDraft>& drafts) {
    std::string text;
    text += std::format("drafts|count={}\n", drafts.size());
    for (const OrbitDraft& draft : drafts) {
        text += canonical_text(draft);
    }
    return text;
}

} // namespace kepler::generation