#pragma once

// K1007-007: deterministic canonical text serialization (contracts.md §4.5,
// REQ-007-006).
//
// Byte-equivalence of canonical text across runs and input reorderings is
// the testable determinism contract and the future store layer's write
// contract. Rules:
//   - fixed field order (the order below is part of the algorithm version);
//   - line-oriented `key=value\n` records;
//   - doubles rendered with std::format shortest-round-trip (locale-
//     independent, no printf locale dependency);
//   - identity fields escaped (backslash, control characters, non-ASCII ->
//     \xNN with uppercase hex) so identity content can never forge a
//     record boundary;
//   - optionals render as '<none>' when absent.

#include <string>
#include <string_view>
#include <vector>

#include "generation/completion.hpp"
#include "generation/eligibility.hpp"

namespace kepler::generation {

// Deterministic escaping of an identity/context string (see header).
std::string escape_identity(std::string_view text);

// One eligibility decision record (fixed field order).
std::string canonical_text(const EligibilityRecord& record);

// Whole eligibility result: one header line + one line per record, in
// decision order (hostname-ascending).
std::string canonical_text(const EligibilityResult& result);

// One orbit draft: header lines, then one line per element provenance,
// then flags/notes lines (fixed order).
std::string canonical_text(const OrbitDraft& draft);

// All drafts in vector order (the completion core's canonical output
// order: eligible-hostname ascending, planet pl_name ascending).
std::string canonical_text(const std::vector<OrbitDraft>& drafts);

} // namespace kepler::generation