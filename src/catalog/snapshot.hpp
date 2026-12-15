#pragma once

// K1007-004 Phase B: durable snapshot cache with checksum verification
// (assignment §4: cache raw responses with source URL/query, retrieval
// time, checksum and metadata; resume/checkpoint behavior that avoids
// repeated requests and handles partial downloads safely; no secrets in
// cache or logs).
//
// Layout per snapshot (default directory: build/catalog-cache/, Git
// ignored):
//   <name>.csv        raw response bytes (exact, unmodified)
//   <name>.meta       key=value metadata (url, query, retrieved_utc,
//                     sha256, byte_count, row_count, precount, endpoint)
//
// Durability protocol: every file is written to <path>.part first and
// renamed into place only after the write completed, so an interrupted
// download can never masquerade as a snapshot. .part files are ignored by
// readers and are overwritten by the next acquire run. Loading always
// re-computes the SHA-256 of the bytes and compares it with the recorded
// checksum (safe checksum validation); any mismatch fails closed.

#include <cstddef>
#include <string>

namespace kepler::catalog {

struct CacheMetadata {
    std::string endpoint;
    std::string url;        // full request URL without secrets (TAP is
                            // key-free; the URL carries only the query)
    std::string query;      // exact TAP query text (single line)
    std::string retrieved_utc; // YYYYMMDDTHHMMSSZ
    std::string sha256;     // lowercase hex of the raw body bytes
    std::size_t byte_count{0};
    std::size_t row_count{0};   // data rows in the validated snapshot
    std::size_t precount{0};    // count(*) reported by the pre-count query
};

// Serializes/parses the metadata as `key=value` lines. Values must not
// contain newlines (the TAP queries are single-line by construction); a
// violating value is rejected.
std::string serialize_cache_metadata(const CacheMetadata& meta);
bool parse_cache_metadata(const std::string& text, CacheMetadata& out,
                          std::string& error_out);

// Current UTC timestamp as YYYYMMDDTHHMMSSZ (the catalog_version value).
std::string utc_timestamp_now();

// Validates a snapshot name: non-empty, characters [A-Za-z0-9._-] only,
// no path separators (defends against path traversal).
bool valid_snapshot_name(const std::string& name);

// Writes the snapshot atomically (.part + rename) together with its
// metadata. Creates `directory` if needed. The body must be non-empty.
// The caller supplies pre-validated metadata (checksum computed over the
// exact body bytes); this function writes exactly what it is given.
bool save_snapshot(const std::string& directory, const std::string& name,
                   const std::string& body, const CacheMetadata& meta,
                   std::string& error_out);

// True when both <name>.csv and <name>.meta exist (a cache hit candidate;
// content validation happens on load).
bool has_snapshot(const std::string& directory, const std::string& name);

// Loads and validates a cached snapshot: parses metadata, reads the body,
// re-computes the SHA-256 and compares it with the recorded checksum and
// byte count. Any mismatch or missing file fails closed.
bool load_snapshot(const std::string& directory, const std::string& name,
                   std::string& body_out, CacheMetadata& meta_out,
                   std::string& error_out);

// Removes a stale <name>.part file if present (used before a fresh
// download; never touches complete snapshots).
bool remove_partial_snapshot(const std::string& directory,
                             const std::string& name,
                             std::string& error_out);

} // namespace kepler::catalog
