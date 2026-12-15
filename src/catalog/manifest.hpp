#pragma once

// K1007-004 Phase B: selection manifest + rejection ledger writers
// (catalog-mapping-and-selection.md §4.4).
//
// Manifest layout (tracked, small): `#`-prefixed metadata lines (selection
// timestamp, exact query, endpoint, snapshot retrieval timestamp, SHA-256,
// row count, pre-count, algorithm version), the header
// `slot,hostname,tier,sy_snum,sy_pnum,planet_count,planets,notes`, then
// exactly one row per selected system (slot 0 = reserved Kepler-1007).
// `planets` is the semicolon-joined pl_name list in ascending order;
// `notes` carries cross-identification / multi-star annotations.
//
// Rejections are written to a separate CSV
// (`reason,hostname,pl_name,detail`). Both writers produce deterministic
// text (same selection + same metadata ⇒ byte-identical output) and write
// atomically (.part + rename), so an interrupted run can never leave a
// half-written manifest.

#include <string>
#include <string_view>

#include "catalog/selection.hpp"
#include "catalog/snapshot.hpp"

namespace kepler::catalog {

// Builds the manifest CSV text. `selection_utc` is the timestamp (the same
// YYYYMMDDTHHMMSSZ format) recorded for the selection run itself;
// `algorithm_version` identifies the documented selection algorithm.
std::string build_selection_manifest(const SelectionResult& selection,
                                     const CacheMetadata& meta,
                                     std::string_view selection_utc,
                                     std::string_view algorithm_version);

// Builds the rejection-ledger CSV text (header + one row per rejection,
// deterministic order).
std::string build_selection_rejections(const SelectionResult& selection);

// Writes `text` to `path` atomically: write <path>.part, then rename.
// Fails closed on any I/O error; never leaves a partial target.
bool write_text_file_atomic(const std::string& path,
                            const std::string& text, std::string& error_out);

} // namespace kepler::catalog
