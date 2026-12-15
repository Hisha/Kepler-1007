#pragma once

// K1007-005 Phase 2: read-only startup database validation (approved plan
// §5, assignment R-005-04/05).
//
// verify_startup_state() checks, in order, over a read-only IQuerySource:
//   1. database identity: SELECT DATABASE() must equal the configured
//      database name (re-verified inside the connection; importer pattern);
//   2. schema state: schema_migrations must contain versions 1/2/3 named
//      foundation / bodies_and_orbits_core / provenance_and_clock — the
//      server NEVER applies migrations itself (R-005-05); a missing or
//      mismatched history produces an actionable "run
//      kepler1007-schema-migrate" error;
//   3. catalog initialization: systems and catalog_sources are non-empty,
//      and at least one star body exists. The K1007-004 importer left no
//      marker row and designates no origin system (every imported system
//      has is_origin = 0; origin designation is a future concern — the
//      schema's origin_unique constraint enforces at most one), so the
//      dataset contract above defines "initialized"; an uninitialized
//      catalog produces an actionable "run kepler1007-catalog import"
//      error.
//
// Every statement issued here is a SELECT. Pure logic over IQuerySource:
// deterministic tests use a fake source with fixture rows (R-005-17).

#include <cstdint>
#include <string>
#include <vector>

#include "server/query_source.hpp"

namespace kepler::server {

struct StartupValidationReport final {
    bool success{false};
    std::string error;      // actionable diagnostic (names tools, never secrets)
    std::string connected_database; // value of SELECT DATABASE() on success
    std::uint64_t systems{0};
    std::uint64_t catalog_sources{0};
    std::uint64_t stars{0};
    std::uint64_t origin_systems{0}; // reported, not required (see header)
};

// Expected migration history (K1007-003, authoritative).
struct ExpectedMigration final {
    std::int64_t version;
    const char* name;
};
inline constexpr ExpectedMigration kExpectedMigrations[] = {
    {1, "foundation"},
    {2, "bodies_and_orbits_core"},
    {3, "provenance_and_clock"},
};

StartupValidationReport verify_startup_state(
    IQuerySource& source, const std::string& expected_database_name) noexcept;

} // namespace kepler::server
