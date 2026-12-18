#pragma once

// K1007-007: catalog eligibility evaluation + deterministic selection
// (REQ-007-001; K1007-006 generation-rules §2.0 R-ELIG-01…04).
//
// Pure computation: no I/O, no DB. Decision records are shape-compatible
// with the proposed `catalog_eligibility` table (schema-review §6.4) — the
// tables themselves are deliberately NOT created (assignment §1).
//
// R-ELIG-01 (conservative, documented): a system is eligible iff its host
// mass is DIRECTLY OBSERVED (state Observed, finite, > 0, unit solar_mass,
// inside the config plausibility window). Rule (b) — defensible derivation
// — has no documented rule in the approved design (the Teff-based mass
// relation is a heuristic and is NOT promoted; R-ELIG-01 / OQ-6). A future
// documented derivation extends the evaluator as an explicit versioned
// branch; it is not invented here. There is NO 1 M_sun placeholder anywhere
// (the superseded R-CMP-MU3/R-CMP-P2 are prohibited by REQ-006-R08).
//
// Exclusion never deletes or modifies records (R-ELIG-02): every evaluated
// host yields exactly one decision record.

#include <cstdint>
#include <string>
#include <vector>

#include "generation/config.hpp"
#include "generation/observations.hpp"

namespace kepler::generation {

enum class EligibilityDecision { Eligible, Excluded };

// Stable reason codes (contracts.md §3.3).
inline constexpr const char* kReasonHostMassObserved = "host_mass_observed";
inline constexpr const char* kReasonHostMassUnavailable =
    "host_mass_unavailable";
inline constexpr const char* kReasonHostMassMalformed = "host_mass_malformed";
inline constexpr const char* kReasonHostMassOutOfRange =
    "host_mass_out_of_range";
inline constexpr const char* kReasonHostMassInvalid = "host_mass_invalid";
inline constexpr const char* kReasonUnexpectedUnit = "unexpected_unit";
inline constexpr const char* kReasonMissingHostname = "missing_hostname";
inline constexpr const char* kReasonDuplicateHostname = "duplicate_hostname";

// One system's decision (future `catalog_eligibility` row shape).
struct EligibilityRecord {
    std::string hostname;
    EligibilityDecision decision{EligibilityDecision::Excluded};
    std::string reason_code;
    std::string reason_detail;
    std::vector<std::string> basis_keys; // ordered observation keys evaluated
    std::string basis_hash;              // sha256 of the canonical basis text
    std::string policy_version;          // config.eligibility_policy_version
};

struct EligibilityResult {
    std::vector<EligibilityRecord> decisions;      // hostname-ascending, one
                                                   // record per input host
    std::vector<std::string> eligible_hostnames;   // subset, same order
};

// Evaluates eligibility for every input host (canonical order: hostname
// byte-ascending; duplicates and empty identities are recorded explicitly
// and never dropped). Deterministic: same inputs + config => byte-identical
// canonical decisions, independent of input ordering (the function
// canonicalizes before evaluating).
//
// No hardcoded system-count limit anywhere (R-ELIG-04): the input set is
// whatever catalog the caller supplies.
EligibilityResult evaluate_eligibility(const std::vector<HostInputs>& hosts,
                                       const GenerationConfig& config);

} // namespace kepler::generation