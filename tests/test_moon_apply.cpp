// K1007-013 Phase 2: moon-population apply-engine validation test
// (REQ-013-005 offline/fake subset; REQ-013-007). CTest name:
// kepler_validation_moon_apply. ALWAYS registered; NO database, NO network,
// NO SDK, NO environment dependency — the transactional engine
// (src/moons/moon_apply_engine.cpp) is exercised over an in-memory fake
// ICatalogConnection (the K1007-010 test_persistence.cpp fake pattern).
//
// Coverage:
//   - authorization gate: empty/mismatched batch identity, config/seed
//     disagreement ⇒ refusal BEFORE any statement (zero queries/executes,
//     no transaction);
//   - happy path: fresh state ⇒ committed; exact row shapes and counts;
//     run parameters JSON identity;
//   - idempotent reapply: second run skips everything, zero new rows;
//   - conflicts (refuse, never overwrite, rollback): drifted entry hash,
//     drifted run parameters, pre-existing body without entry, drifted
//     outcome;
//   - fail-closed parent resolution (missing parent ⇒ failed + rollback);
//   - fault injection at EVERY query/execute boundary and at commit ⇒
//     rollback to zero partial state;
//   - statement audit: every issued statement is an allowed SELECT/INSERT
//     shape; UPDATE/DELETE/DDL never appear; NASA source tables are never
//     named;
//   - warning codes/severities are the documented policy set.
//
// All checks are explicit result inspections (no assert) and remain
// active in Release.

#include "moons/moon_apply_engine.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace kepler::moons;
using kepler::catalog::DbParam;
using kepler::catalog::DbValue;
using kepler::catalog::ICatalogConnection;

int g_checks = 0;
int g_failures = 0;

void check_result(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

#define CHECK(cond) check_result(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) check_result(static_cast<bool>(cond), msg)

DbValue fake_int(std::int64_t value) {
    DbValue v;
    v.kind = DbValue::Kind::Integer;
    v.integer = value;
    return v;
}
DbValue fake_text(std::string value) {
    DbValue v;
    v.kind = DbValue::Kind::Text;
    v.text = std::move(value);
    return v;
}
DbValue fake_null() { return DbValue{}; }
DbValue fake_number(double value) {
    DbValue v;
    v.kind = DbValue::Kind::Double;
    v.number = value;
    return v;
}

// Moon seeds are full-range 64-bit unsigned values (BIGINT UNSIGNED in the
// real schema). DbValue cannot represent values above INT64_MAX faithfully,
// so the fake stores seed cells as decimal text; the engine binds them via
// DbParam::Kind::UInt64 (K1007-013: seeds above INT64_MAX must never wrap
// negative or the real server rejects them with error 1264).
DbValue fake_seed(std::uint64_t value) {
    DbValue v;
    v.kind = DbValue::Kind::Text;
    v.text = std::to_string(value);
    return v;
}

// Reads an unsigned seed bind. Non-negative Integer binds are accepted for
// robustness; a negative or non-numeric seed bind is a fake-visible defect.
std::uint64_t seed_param(const DbParam& param) {
    if (param.kind == DbParam::Kind::UInt64) {
        return param.uint64;
    }
    if (param.kind == DbParam::Kind::Integer && param.integer >= 0) {
        return static_cast<std::uint64_t>(param.integer);
    }
    CHECK_MSG(false, "seed bind must be UInt64 (or non-negative Integer)");
    return 0;
}

// ── In-memory stand-in for the moon apply target ───────────────────────────

// One state generation: `committed` holds visible rows; `staged` is a deep
// copy taken at begin() so ROLLBACK restores it exactly. Every write
// mutates `committed` directly. Sufficient (and deterministic) because
// the engine either commits or rolls back within one apply.
class FakeMoonConnection : public ICatalogConnection {
public:
    // Row layouts (positional-stable, mirroring the V009/engine contract):
    // runs:      run_id, generator_key, generator_version, seed,
    //            parameters, status
    // planets:   body_id, system_id, local_designation (type 'planet' only)
    // systems:   system_id, internal_designation
    // bodies:    body_id, system_id, type_key, local_designation,
    //            display_name, mass, mass_quality, radius, radius_quality
    // orbits:    orbit_id, body_id, parent_body_id, mu_source,
    //            orbit_provenance
    // provenance: body_id, origin, generation_run_id, body_seed (decimal
    //            text — unsigned seed, see fake_seed)
    // entries:   entry_id, body_id, generation_run_id, parent_body_id,
    //            moon_seed (decimal text), policy_version, config_identity,
    //            canonical_hash
    // outcomes:  outcome_id, generation_run_id, parent_body_id, decision,
    //            reason_code (nullable), moon_count, inputs_hash,
    //            notes (nullable)
    // warnings:  warning_id, entry_id, warning_code, severity
    std::vector<std::vector<DbValue>> runs;
    std::vector<std::vector<DbValue>> planets;
    std::vector<std::vector<DbValue>> systems;
    std::vector<std::vector<DbValue>> bodies;
    std::vector<std::vector<DbValue>> orbits;
    std::vector<std::vector<DbValue>> provenance;
    std::vector<std::vector<DbValue>> entries;
    std::vector<std::vector<DbValue>> outcomes;
    std::vector<std::vector<DbValue>> warnings;

    // ── Fault injection ──
    std::size_t fail_query_at = 0;  // 1-based Nth query fails (0=off)
    std::size_t fail_execute_at = 0; // 1-based Nth execute fails (0=off)
    bool fail_commit = false;
    bool fail_begin = false;

    // ── Audit ──
    std::vector<std::string> statements; // every execute() SQL, in order
    std::vector<std::string> queries;    // every query() SQL, in order
    struct RecordedBind {
        std::string sql;
        std::vector<DbParam> params;
    };
    std::vector<RecordedBind> binds; // every statement's params, in order
    int begin_count = 0;
    int commit_count = 0;
    int rollback_count = 0;

    std::int64_t run_seq = 0;
    std::int64_t body_seq = 1000;
    std::int64_t orbit_seq = 0;
    std::int64_t entry_seq = 0;
    std::int64_t outcome_seq = 0;
    std::int64_t warning_seq = 0;

    // ── Seeding helpers (pre-existing DB state) ──
    std::int64_t seed_system(std::string_view designation) {
        systems.push_back(
            {fake_int(static_cast<std::int64_t>(systems.size()) + 1),
             fake_text(std::string(designation))});
        return static_cast<std::int64_t>(systems.size());
    }
    std::int64_t seed_planet(std::int64_t system_id,
                             std::string_view local_designation) {
        const std::int64_t body_id =
            static_cast<std::int64_t>(planets.size()) + 100;
        planets.push_back(
            {fake_int(body_id), fake_int(system_id),
             fake_text(std::string(local_designation))});
        return body_id;
    }
    void seed_body(std::int64_t system_id, std::string_view type_key,
                   std::string_view local_designation) {
        bodies.push_back({fake_int(++body_seq), fake_int(system_id),
                          fake_text(std::string(type_key)),
                          fake_text(std::string(local_designation)),
                          fake_text("seeded"), fake_number(1.0),
                          fake_text("generated"), fake_number(1.0),
                          fake_text("generated")});
    }

    // Total committed rows across every table (zero-partial-state probe).
    std::size_t total_rows() const {
        return runs.size() + bodies.size() + orbits.size() +
               provenance.size() + entries.size() + outcomes.size() +
               warnings.size();
    }

    bool begin(std::string& error_out) override {
        ++begin_count;
        if (fail_begin) {
            error_out = "fake begin failure";
            return false;
        }
        staged_runs = runs;
        staged_bodies = bodies;
        staged_orbits = orbits;
        staged_provenance = provenance;
        staged_entries = entries;
        staged_outcomes = outcomes;
        staged_warnings = warnings;
        return true;
    }
    bool commit(std::string& error_out) override {
        ++commit_count;
        if (fail_commit) {
            error_out = "fake commit failure";
            return false;
        }
        return true;
    }
    bool rollback(std::string& error_out) override {
        ++rollback_count;
        if (!staged_runs) {
            return true; // nothing was staged (e.g. begin failed)
        }
        runs = std::move(*staged_runs);
        bodies = std::move(*staged_bodies);
        orbits = std::move(*staged_orbits);
        provenance = std::move(*staged_provenance);
        entries = std::move(*staged_entries);
        outcomes = std::move(*staged_outcomes);
        warnings = std::move(*staged_warnings);
        staged_runs.reset();
        staged_bodies.reset();
        staged_orbits.reset();
        staged_provenance.reset();
        staged_entries.reset();
        staged_outcomes.reset();
        staged_warnings.reset();
        return true;
    }

    bool query(std::string_view sql, const std::vector<DbParam>& params,
               std::vector<std::vector<DbValue>>& rows_out,
               std::string& error_out) override {
        queries.emplace_back(sql);
        binds.push_back({std::string(sql), params});
        rows_out.clear();
        if (fail_query_at > 0 && queries.size() >= fail_query_at) {
            error_out = "fake query failure";
            return false;
        }
        if (sql.find("FROM generation_runs WHERE generator_key") !=
            std::string_view::npos) {
            for (const auto& row : runs) {
                if (row[1].text == params[0].text &&
                    row[2].text == params[1].text &&
                    row[3].integer == params[2].integer) {
                    rows_out.push_back({row[0]});
                    return true;
                }
            }
            return true; // absent
        }
        if (sql.find("SELECT parameters FROM generation_runs") !=
            std::string_view::npos) {
            for (const auto& row : runs) {
                if (row[0].integer == params[0].integer) {
                    rows_out.push_back({row[4]});
                    return true;
                }
            }
            return true;
        }
        if (sql.find("JOIN systems") != std::string_view::npos) {
            std::int64_t system_id = 0;
            for (const auto& row : systems) {
                if (row[1].text == params[0].text) {
                    system_id = row[0].integer;
                }
            }
            for (const auto& row : planets) {
                if (row[1].integer == system_id &&
                    row[2].text == params[1].text) {
                    rows_out.push_back({row[0], row[1]});
                    return true;
                }
            }
            return true; // absent
        }
        if (sql.find("FROM moon_population_outcomes") !=
            std::string_view::npos) {
            for (const auto& row : outcomes) {
                if (row[1].integer == params[0].integer &&
                    row[2].integer == params[1].integer) {
                    // Project exactly the engine's SELECT list: decision,
                    // reason_code, moon_count, inputs_hash, IFNULL(notes,
                    // '').
                    rows_out.push_back(
                        {row[3], row[4], row[5], row[6],
                         row[7].kind == DbValue::Kind::Null
                             ? fake_text(std::string())
                             : row[7]});
                    return true;
                }
            }
            return true;
        }
        if (sql.find("FROM moon_population_entries") !=
            std::string_view::npos) {
            const std::string seed_text = std::to_string(seed_param(params[1]));
            for (const auto& row : entries) {
                if (row[2].integer == params[0].integer &&
                    row[4].text == seed_text) {
                    // Project exactly the engine's SELECT list: entry_id,
                    // body_id, parent_body_id, canonical_hash.
                    rows_out.push_back({row[0], row[1], row[3], row[7]});
                    return true;
                }
            }
            return true;
        }
        if (sql.find("SELECT body_id FROM celestial_bodies") !=
            std::string_view::npos) {
            for (const auto& row : bodies) {
                if (row[1].integer == params[0].integer &&
                    row[3].text == params[1].text) {
                    rows_out.push_back({row[0]});
                    return true;
                }
            }
            return true;
        }
        error_out = "fake: unexpected query";
        return false;
    }

    bool execute(std::string_view sql, const std::vector<DbParam>& params,
                 std::int64_t& last_insert_id_out,
                 std::string& error_out) override {
        statements.emplace_back(sql);
        binds.push_back({std::string(sql), params});
        last_insert_id_out = 0;
        if (fail_execute_at > 0 && statements.size() >= fail_execute_at) {
            error_out = "fake execute failure";
            return false;
        }
        if (sql.find("INSERT INTO generation_runs") !=
            std::string_view::npos) {
            for (const auto& row : runs) {
                if (row[1].text == params[0].text &&
                    row[2].text == params[1].text &&
                    row[3].integer == params[2].integer) {
                    error_out = "fake: duplicate generation run triple";
                    return false;
                }
            }
            runs.push_back({fake_int(++run_seq), fake_text(params[0].text),
                            fake_text(params[1].text),
                            fake_int(params[2].integer),
                            fake_text(params[3].text),
                            fake_text("completed")});
            last_insert_id_out = run_seq;
            return true;
        }
        if (sql.find("INSERT INTO moon_population_outcomes") !=
            std::string_view::npos) {
            for (const auto& row : outcomes) {
                if (row[1].integer == params[0].integer &&
                    row[2].integer == params[1].integer) {
                    error_out = "fake: duplicate (run, parent) outcome";
                    return false;
                }
            }
            outcomes.push_back(
                {fake_int(++outcome_seq), fake_int(params[0].integer),
                 fake_int(params[1].integer), fake_text(params[2].text),
                 params[3].kind == DbParam::Kind::Null
                     ? fake_null()
                     : fake_text(params[3].text),
                 fake_int(params[4].integer), fake_text(params[5].text),
                 params[6].kind == DbParam::Kind::Null
                     ? fake_null()
                     : fake_text(params[6].text)});
            last_insert_id_out = outcome_seq;
            return true;
        }
        if (sql.find("INSERT INTO celestial_bodies") !=
            std::string_view::npos) {
            for (const auto& row : bodies) {
                if (row[1].integer == params[0].integer &&
                    row[3].text == params[1].text) {
                    error_out = "fake: duplicate (system, designation)";
                    return false;
                }
            }
            bodies.push_back(
                {fake_int(++body_seq), fake_int(params[0].integer),
                 fake_text("moon"), fake_text(params[1].text),
                 fake_text(params[2].text), fake_number(params[3].number),
                 fake_text("generated"), fake_number(params[4].number),
                 fake_text("generated")});
            last_insert_id_out = body_seq;
            return true;
        }
        if (sql.find("INSERT INTO body_provenance") !=
            std::string_view::npos) {
            provenance.push_back({fake_int(params[0].integer),
                                  fake_text("generated"),
                                  fake_int(params[1].integer),
                                  fake_seed(seed_param(params[2]))});
            return true;
        }
        if (sql.find("INSERT INTO orbits") != std::string_view::npos) {
            for (const auto& row : orbits) {
                if (row[1].integer == params[0].integer) {
                    error_out = "fake: duplicate orbit body";
                    return false;
                }
            }
            orbits.push_back(
                {fake_int(++orbit_seq), fake_int(params[0].integer),
                 fake_int(params[1].integer), fake_text("generated"),
                 fake_text("generated")});
            last_insert_id_out = orbit_seq;
            return true;
        }
        if (sql.find("INSERT INTO moon_population_entries") !=
            std::string_view::npos) {
            const std::string seed_text = std::to_string(seed_param(params[3]));
            for (const auto& row : entries) {
                if (row[1].integer == params[0].integer ||
                    (row[2].integer == params[1].integer &&
                     row[4].text == seed_text)) {
                    error_out = "fake: duplicate moon entry";
                    return false;
                }
            }
            entries.push_back(
                {fake_int(++entry_seq), fake_int(params[0].integer),
                 fake_int(params[1].integer), fake_int(params[2].integer),
                 fake_seed(seed_param(params[3])), fake_text(params[4].text),
                 fake_text(params[5].text), fake_text(params[6].text)});
            last_insert_id_out = entry_seq;
            return true;
        }
        if (sql.find("INSERT INTO moon_population_warnings") !=
            std::string_view::npos) {
            for (const auto& row : warnings) {
                if (row[1].integer == params[0].integer &&
                    row[2].text == params[1].text) {
                    error_out = "fake: duplicate (entry, code) warning";
                    return false;
                }
            }
            warnings.push_back({fake_int(++warning_seq),
                                fake_int(params[0].integer),
                                fake_text(params[1].text),
                                fake_text(params[2].text)});
            last_insert_id_out = warning_seq;
            return true;
        }
        error_out = "fake: unexpected statement";
        return false;
    }

private:
    std::optional<std::vector<std::vector<DbValue>>> staged_runs;
    std::optional<std::vector<std::vector<DbValue>>> staged_bodies;
    std::optional<std::vector<std::vector<DbValue>>> staged_orbits;
    std::optional<std::vector<std::vector<DbValue>>> staged_provenance;
    std::optional<std::vector<std::vector<DbValue>>> staged_entries;
    std::optional<std::vector<std::vector<DbValue>>> staged_outcomes;
    std::optional<std::vector<std::vector<DbValue>>> staged_warnings;
};

// ── Fixture: deterministic population over a two-planet system ────────────

struct Fixture {
    FakeMoonConnection fake;
    MoonConfig config;
    MoonPopulationResult result;
    std::int64_t system_id = 0;
    std::int64_t planet_b = 0; // generated parent
    std::int64_t planet_c = 0; // skipped (not activated) parent
};

// Deterministic population over a two-planet system: a giant-planet-class
// input that produces moons, plus a non-activated duplicate that must be
// skipped (parent_not_activated).
Fixture make_fixture() {
    Fixture fx;
    fx.system_id = fx.fake.seed_system("TestSys");
    fx.planet_b = fx.fake.seed_planet(fx.system_id, "TestSys b");
    fx.planet_c = fx.fake.seed_planet(fx.system_id, "TestSys c");

    // Jupiter-like input (the same known-good fixture shape as
    // tests/test_moons.cpp::jupiter_like, which asserts moon generation):
    // a = 5.2 AU, e = 0.0489, M = 1.8982e27 kg, R = 6.9911e7 m, single
    // solar-mass host.
    constexpr double kG = 6.67430e-11;
    constexpr double kAU = 1.495978707e11;
    constexpr double kSolarMass = 1.98847e30;
    MoonPlanetInput b;
    b.system_designation = "TestSys";
    b.planet_designation = "TestSys b";
    b.has_active_orbit = true;
    b.has_planet_mass = true;
    b.planet_mass_kg = 1.8982e27;
    b.has_planet_radius = true;
    b.planet_radius_m = 6.9911e7;
    b.has_host_mass = true;
    b.host_mass_kg = kSolarMass;
    b.parent_is_single_star = true;
    b.semi_major_axis_m = 5.2 * kAU;
    b.eccentricity = 0.0489;
    b.mu_m3_s2 = kG * (kSolarMass + b.planet_mass_kg);
    b.epoch_game_us = 1'700'000'000'000'000;

    MoonPlanetInput c = b;
    c.planet_designation = "TestSys c";
    c.has_active_orbit = false; // deferred/unactivated ⇒ parent_not_activated

    MoonConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = 6.67430e-11;
    constants.earth_mass_kg = 5.9722e24;

    std::string error;
    if (!generate_moon_population({b, c}, fx.config, constants, fx.result,
                                  error)) {
        std::cerr << "fixture generation failed: " << error << '\n';
        std::exit(1);
    }
    return fx;
}

std::size_t count_moons(const MoonPopulationResult& result) {
    std::size_t total = 0;
    for (const auto& outcome : result.outcomes) {
        total += outcome.moons.size();
    }
    return total;
}

std::size_t count_warnings(const MoonPopulationResult& result) {
    std::size_t total = 0;
    for (const auto& outcome : result.outcomes) {
        for (const auto& moon : outcome.moons) {
            total += moon.warnings.size();
        }
    }
    return total;
}

// Statement audit: every issued statement must be an allowed
// SELECT/INSERT shape (schema-and-identity-contract.md §4); UPDATE /
// DELETE / DDL never appear; NASA source tables are never named.
void audit_statements(const FakeMoonConnection& fake) {
    for (const std::string& sql : fake.queries) {
        CHECK_MSG(sql.rfind("SELECT", 0) == 0,
                  "query is not a SELECT: " + sql);
        for (const char* table : {"catalog_observations", "catalog_sources",
                                  "system_catalog_ids", "catalog_eligibility",
                                  "orbit_solutions", "orbit_apply_batches",
                                  "orbit_apply_entries", "schema_migrations",
                                  "game_constants"}) {
            CHECK_MSG(sql.find(table) == std::string::npos,
                      "query names a protected/foreign table '" +
                          std::string(table) + "': " + sql);
        }
    }
    for (const std::string& sql : fake.statements) {
        CHECK_MSG(sql.rfind("INSERT INTO", 0) == 0,
                  "statement is not an INSERT: " + sql);
        for (const char* table : {"catalog_observations", "catalog_sources",
                                  "system_catalog_ids", "catalog_eligibility",
                                  "orbit_solutions", "orbit_apply_batches",
                                  "orbit_apply_entries", "schema_migrations",
                                  "game_constants"}) {
            CHECK_MSG(sql.find(table) == std::string::npos,
                      "INSERT names a protected/foreign table '" +
                          std::string(table) + "': " + sql);
        }
    }
}

// ── 1. Authorization gate ──────────────────────────────────────────────────

void test_authorization_gate() {
    Fixture fx = make_fixture();
    MoonApplyRequest request;
    request.config = fx.config;
    request.result = fx.result;

    // (a) No approved identity ⇒ refused BEFORE any statement.
    request.approved_batch_hash.clear();
    MoonApplyEngine engine(fx.fake);
    MoonApplyReport report = engine.apply(request);
    CHECK_MSG(report.status == MoonApplyReport::Status::AuthorizationRefused,
              "empty approval must be refused");
    CHECK(fx.fake.queries.empty());
    CHECK(fx.fake.statements.empty());
    CHECK(fx.fake.begin_count == 0);
    CHECK(fx.fake.commit_count == 0);
    CHECK(fx.fake.rollback_count == 0);

    // (b) Mismatched identity ⇒ refused.
    request.approved_batch_hash = std::string(64, '0');
    report = engine.apply(request);
    CHECK_MSG(report.status == MoonApplyReport::Status::AuthorizationRefused,
              "mismatched approval must be refused");
    CHECK(fx.fake.queries.empty());
    CHECK(fx.fake.statements.empty());

    // (c) Result/config identity disagreement ⇒ refused.
    request.approved_batch_hash = fx.result.batch_hash;
    request.result.config_identity = std::string(64, 'f');
    report = engine.apply(request);
    CHECK_MSG(
        report.status == MoonApplyReport::Status::AuthorizationRefused,
        "config_identity disagreement must be refused");
    CHECK(fx.fake.queries.empty());

    // (d) Result/seed disagreement ⇒ refused.
    request = MoonApplyRequest{};
    request.config = fx.config;
    request.result = fx.result;
    request.result.seed = fx.result.seed + 1;
    request.approved_batch_hash = fx.result.batch_hash;
    report = engine.apply(request);
    CHECK_MSG(report.status == MoonApplyReport::Status::AuthorizationRefused,
              "seed disagreement must be refused");
    CHECK(fx.fake.queries.empty());

    // Sanity: the fixture must actually produce moons (else the remaining
    // engine tests would be vacuous).
    CHECK_MSG(count_moons(fx.result) >= 1,
              "fixture must generate at least one moon");
}

// ── 2. Happy path (fresh state) ────────────────────────────────────────────

void test_happy_path() {
    Fixture fx = make_fixture();
    MoonApplyRequest request;
    request.config = fx.config;
    request.result = fx.result;
    request.approved_batch_hash = fx.result.batch_hash;

    MoonApplyEngine engine(fx.fake);
    const MoonApplyReport report = engine.apply(request);
    CHECK_MSG(report.status == MoonApplyReport::Status::Committed,
              std::string("fresh apply must commit: ") + report.error);
    CHECK(report.run_id > 0);
    CHECK(report.batch_hash == fx.result.batch_hash);

    const std::size_t moons = count_moons(fx.result);
    const std::size_t warnings = count_warnings(fx.result);
    CHECK(report.bodies_written == moons);
    CHECK(report.orbits_written == moons);
    CHECK(report.provenance_written == moons);
    CHECK(report.entries_written == moons);
    CHECK(report.outcomes_written == fx.result.outcomes.size());
    CHECK(report.warnings_written == warnings);
    CHECK(report.moons_skipped == 0);
    CHECK(report.outcomes_skipped == 0);

    // Row shapes.
    CHECK(fx.fake.runs.size() == 1);
    CHECK(fx.fake.runs[0][1].text == fx.config.generator_key);
    CHECK(fx.fake.runs[0][2].text == fx.config.algorithm_version);
    CHECK(fx.fake.runs[0][3].integer ==
          static_cast<std::int64_t>(fx.config.seed));
    CHECK(fx.fake.runs[0][4].text.find(fx.result.config_identity) !=
          std::string::npos);
    CHECK(fx.fake.runs[0][4].text.find(fx.result.batch_hash) !=
          std::string::npos);
    CHECK(fx.fake.bodies.size() == moons);
    CHECK(fx.fake.orbits.size() == moons);
    CHECK(fx.fake.provenance.size() == moons);
    CHECK(fx.fake.entries.size() == moons);
    CHECK(fx.fake.outcomes.size() == fx.result.outcomes.size());
    CHECK(fx.fake.warnings.size() == warnings);
    for (const auto& body : fx.fake.bodies) {
        CHECK_MSG(body[2].text == "moon", "inserted body must be type moon");
        CHECK_MSG(body[6].text == "generated",
                  "mass quality must be 'generated'");
        CHECK_MSG(body[8].text == "generated",
                  "radius quality must be 'generated'");
        CHECK_MSG(body[1].integer == fx.system_id,
                  "moon must live in the parent's system");
    }
    for (const auto& entry : fx.fake.entries) {
        CHECK_MSG(entry[5].text == fx.config.policy_version,
                  "entry policy_version must be the pinned policy");
        CHECK_MSG(entry[6].text == fx.result.config_identity,
                  "entry config_identity must match the result");
        CHECK_MSG(entry[7].text.size() == 64,
                  "entry canonical_hash must be 64 hex chars");
    }
    // The skipped (not activated) parent must be recorded with its reason.
    bool saw_skip = false;
    for (const auto& outcome : fx.fake.outcomes) {
        if (outcome[2].integer == fx.planet_c) {
            saw_skip = outcome[3].text == "skipped" &&
                       outcome[4].text == "parent_not_activated" &&
                       outcome[5].integer == 0;
        }
    }
    CHECK_MSG(saw_skip, "skipped parent outcome shape");

    audit_statements(fx.fake);
    CHECK(fx.fake.begin_count == 1);
    CHECK(fx.fake.commit_count == 1);
    CHECK(fx.fake.rollback_count == 0);
}

// ── 3. Idempotent reapply ──────────────────────────────────────────────────

void test_idempotent_reapply() {
    Fixture fx = make_fixture();
    MoonApplyRequest request;
    request.config = fx.config;
    request.result = fx.result;
    request.approved_batch_hash = fx.result.batch_hash;

    MoonApplyEngine engine(fx.fake);
    CHECK(engine.apply(request).status ==
          MoonApplyReport::Status::Committed);
    const std::size_t rows_after_first = fx.fake.total_rows();
    CHECK(rows_after_first > 0);

    // Second apply of the identical batch: everything must skip.
    const MoonApplyReport second = engine.apply(request);
    CHECK_MSG(second.status == MoonApplyReport::Status::Committed,
              std::string("reapply must commit as no-op: ") + second.error);
    CHECK(second.bodies_written == 0);
    CHECK(second.orbits_written == 0);
    CHECK(second.provenance_written == 0);
    CHECK(second.entries_written == 0);
    CHECK(second.outcomes_written == 0);
    CHECK(second.warnings_written == 0);
    CHECK(second.moons_skipped == count_moons(fx.result));
    CHECK(second.outcomes_skipped == fx.result.outcomes.size());
    CHECK(fx.fake.total_rows() == rows_after_first);
    CHECK(fx.fake.commit_count == 2);
    CHECK(fx.fake.rollback_count == 0);
}

// ── 4. Conflicts (refuse; never overwrite; rollback) ───────────────────────

void test_conflicts() {
    // (a) Drifted entry hash ⇒ conflict, rollback, no overwrite.
    {
        Fixture fx = make_fixture();
        MoonApplyRequest request;
        request.config = fx.config;
        request.result = fx.result;
        request.approved_batch_hash = fx.result.batch_hash;
        MoonApplyEngine engine(fx.fake);
        CHECK(engine.apply(request).status ==
              MoonApplyReport::Status::Committed);
        // Simulate drift: the stored canonical hash no longer matches.
        fx.fake.entries[0][7] = fake_text(std::string(64, 'a'));
        const std::size_t rows = fx.fake.total_rows();
        const MoonApplyReport second = engine.apply(request);
        CHECK_MSG(second.status == MoonApplyReport::Status::Conflict,
                  "drifted entry hash must conflict");
        CHECK(!second.conflicts.empty());
        CHECK(fx.fake.commit_count == 1); // only the first apply committed
        CHECK(fx.fake.rollback_count == 1);
        CHECK(fx.fake.entries[0][7].text == std::string(64, 'a'));
        CHECK(fx.fake.total_rows() == rows); // no partial state added
    }
    // (b) Drifted run parameters ⇒ conflict.
    {
        Fixture fx = make_fixture();
        MoonApplyRequest request;
        request.config = fx.config;
        request.result = fx.result;
        request.approved_batch_hash = fx.result.batch_hash;
        MoonApplyEngine engine(fx.fake);
        CHECK(engine.apply(request).status ==
              MoonApplyReport::Status::Committed);
        fx.fake.runs[0][4] = fake_text("{\"tampered\":true}");
        const MoonApplyReport second = engine.apply(request);
        CHECK_MSG(second.status == MoonApplyReport::Status::Conflict,
                  "drifted run parameters must conflict");
        CHECK(fx.fake.commit_count == 1);
        CHECK(fx.fake.rollback_count == 1);
        CHECK(fx.fake.runs.size() == 1);
        CHECK(fx.fake.runs[0][4].text == "{\"tampered\":true}");
    }
    // (c) Pre-existing body under a moon designation without an entry ⇒
    //     conflict; the body is never overwritten.
    {
        Fixture fx = make_fixture();
        // Find the first designation the run would produce and pre-seed it
        // (the generated parent is always planet b; planet c is skipped).
        std::string pre_designation;
        for (const auto& outcome : fx.result.outcomes) {
            if (!outcome.moons.empty()) {
                pre_designation = moon_local_designation(
                    outcome.system_designation,
                    outcome.moons.front().designation_number);
                break;
            }
        }
        CHECK(!pre_designation.empty());
        fx.fake.seed_body(fx.system_id, "moon", pre_designation);
        const std::size_t bodies_before = fx.fake.bodies.size();

        MoonApplyRequest request;
        request.config = fx.config;
        request.result = fx.result;
        request.approved_batch_hash = fx.result.batch_hash;
        MoonApplyEngine engine(fx.fake);
        const MoonApplyReport report = engine.apply(request);
        CHECK_MSG(report.status == MoonApplyReport::Status::Conflict,
                  "pre-existing moon body must conflict");
        CHECK(fx.fake.bodies.size() == bodies_before);
        CHECK(fx.fake.commit_count == 0);
        CHECK(fx.fake.rollback_count == 1);
        // Rollback must have removed the engine-created run row but kept
        // the pre-seeded body.
        CHECK(fx.fake.runs.empty());
        CHECK(fx.fake.bodies.size() == bodies_before);
    }
    // (d) Drifted outcome ⇒ conflict.
    {
        Fixture fx = make_fixture();
        MoonApplyRequest request;
        request.config = fx.config;
        request.result = fx.result;
        request.approved_batch_hash = fx.result.batch_hash;
        MoonApplyEngine engine(fx.fake);
        CHECK(engine.apply(request).status ==
              MoonApplyReport::Status::Committed);
        fx.fake.outcomes[0][6] = fake_text(std::string(64, 'b')); // hash drift
        const MoonApplyReport second = engine.apply(request);
        CHECK_MSG(second.status == MoonApplyReport::Status::Conflict,
                  "drifted outcome inputs_hash must conflict");
        CHECK(fx.fake.commit_count == 1);
        CHECK(fx.fake.rollback_count == 1);
    }
}

// ── 5. Fail-closed parent resolution ───────────────────────────────────────

void test_missing_parent() {
    Fixture fx = make_fixture();
    // Remove the generated parent from the resolvable planet set.
    fx.fake.planets.erase(
        std::remove_if(fx.fake.planets.begin(), fx.fake.planets.end(),
                       [](const std::vector<DbValue>& row) {
                           return row[0].integer == 100 + 0 ||
                                  row[2].text == "TestSys b";
                       }),
        fx.fake.planets.end());
    MoonApplyRequest request;
    request.config = fx.config;
    request.result = fx.result;
    request.approved_batch_hash = fx.result.batch_hash;
    MoonApplyEngine engine(fx.fake);
    const MoonApplyReport report = engine.apply(request);
    CHECK_MSG(report.status == MoonApplyReport::Status::Failed,
              "missing parent must fail the apply closed");
    CHECK(fx.fake.commit_count == 0);
    CHECK(fx.fake.rollback_count == 1);
    CHECK(fx.fake.total_rows() == 0); // zero partial state
}

// ── 6. Fault injection at every boundary ───────────────────────────────────

void test_fault_injection() {
    // Begin failure: refused, no transaction side effects beyond the
    // failed begin attempt.
    {
        Fixture fx = make_fixture();
        fx.fake.fail_begin = true;
        MoonApplyRequest request;
        request.config = fx.config;
        request.result = fx.result;
        request.approved_batch_hash = fx.result.batch_hash;
        MoonApplyEngine engine(fx.fake);
        const MoonApplyReport report = engine.apply(request);
        CHECK_MSG(report.status == MoonApplyReport::Status::Failed,
                  "begin failure must fail the apply");
        CHECK(fx.fake.commit_count == 0);
        CHECK(fx.fake.total_rows() == 0);
    }
    // Commit failure ⇒ rollback, zero partial state.
    {
        Fixture fx = make_fixture();
        fx.fake.fail_commit = true;
        MoonApplyRequest request;
        request.config = fx.config;
        request.result = fx.result;
        request.approved_batch_hash = fx.result.batch_hash;
        MoonApplyEngine engine(fx.fake);
        const MoonApplyReport report = engine.apply(request);
        CHECK_MSG(report.status == MoonApplyReport::Status::Failed,
                  "commit failure must fail the apply");
        CHECK(fx.fake.rollback_count == 1);
        CHECK(fx.fake.total_rows() == 0);
    }
    // Every query boundary.
    {
        Fixture fx = make_fixture();
        const std::size_t query_count = [&] {
            MoonApplyRequest request;
            request.config = fx.config;
            request.result = fx.result;
            request.approved_batch_hash = fx.result.batch_hash;
            MoonApplyEngine engine(fx.fake);
            engine.apply(request);
            return fx.fake.queries.size();
        }();
        CHECK(query_count >= 4);
        for (std::size_t at = 1; at <= query_count; ++at) {
            Fixture probe = make_fixture();
            probe.fake.fail_query_at = at;
            MoonApplyRequest request;
            request.config = probe.config;
            request.result = probe.result;
            request.approved_batch_hash = probe.result.batch_hash;
            MoonApplyEngine engine(probe.fake);
            const MoonApplyReport report = engine.apply(request);
            CHECK_MSG(report.status == MoonApplyReport::Status::Failed,
                      "query fault at " + std::to_string(at) +
                          " must fail the apply");
            CHECK_MSG(probe.fake.commit_count == 0,
                      "query fault at " + std::to_string(at) +
                          " must not commit");
            CHECK_MSG(probe.fake.rollback_count == 1,
                      "query fault at " + std::to_string(at) +
                          " must roll back");
            CHECK_MSG(probe.fake.total_rows() == 0,
                      "query fault at " + std::to_string(at) +
                          " must leave zero partial state");
        }
    }
    // Every execute boundary.
    {
        Fixture fx = make_fixture();
        const std::size_t execute_count = [&] {
            MoonApplyRequest request;
            request.config = fx.config;
            request.result = fx.result;
            request.approved_batch_hash = fx.result.batch_hash;
            MoonApplyEngine engine(fx.fake);
            engine.apply(request);
            return fx.fake.statements.size();
        }();
        CHECK(execute_count >= 6);
        for (std::size_t at = 1; at <= execute_count; ++at) {
            Fixture probe = make_fixture();
            probe.fake.fail_execute_at = at;
            MoonApplyRequest request;
            request.config = probe.config;
            request.result = probe.result;
            request.approved_batch_hash = probe.result.batch_hash;
            MoonApplyEngine engine(probe.fake);
            const MoonApplyReport report = engine.apply(request);
            CHECK_MSG(report.status == MoonApplyReport::Status::Failed,
                      "execute fault at " + std::to_string(at) +
                          " must fail the apply");
            CHECK_MSG(probe.fake.commit_count == 0,
                      "execute fault at " + std::to_string(at) +
                          " must not commit");
            CHECK_MSG(probe.fake.rollback_count == 1,
                      "execute fault at " + std::to_string(at) +
                          " must roll back");
            CHECK_MSG(probe.fake.total_rows() == 0,
                      "execute fault at " + std::to_string(at) +
                          " must leave zero partial state");
        }
    }
}

// ── 7. Warning codes and severities ────────────────────────────────────────

void test_warning_rows() {
    Fixture fx = make_fixture();
    MoonApplyRequest request;
    request.config = fx.config;
    request.result = fx.result;
    request.approved_batch_hash = fx.result.batch_hash;
    MoonApplyEngine engine(fx.fake);
    CHECK(engine.apply(request).status ==
          MoonApplyReport::Status::Committed);
    CHECK(fx.fake.warnings.size() == count_warnings(fx.result));
    for (const auto& warning : fx.fake.warnings) {
        const std::string code = warning[2].text;
        const std::string severity = warning[3].text;
        const bool known =
            code == "parent_radius_assumed" ||
            code == "large_satellite_exception" || code == "density_assumed" ||
            code == "inclination_plane_assumed" || code == "synthetic_phase";
        CHECK_MSG(known, "warning code outside the policy set: " + code);
        const bool severity_ok =
            (code == "parent_radius_assumed" ||
             code == "large_satellite_exception")
                ? severity == "warn"
                : severity == "info";
        CHECK_MSG(severity_ok,
                  "warning severity mismatch for code " + code + ": " +
                      severity);
    }
}

// ── 8. Unsigned seed binds (regression: seeds above INT64_MAX) ──────────────

// Moon seeds are full-range uint64 values stored in BIGINT UNSIGNED
// columns. The engine must bind them as DbParam::Kind::UInt64 with the
// exact value: binding through Integer wraps seeds above INT64_MAX
// negative and the real MariaDB server rejects them (error 1264,
// sqlstate 22003 — observed on the first real-DB apply attempt, K1007-013).
void test_uint64_seed_binds() {
    Fixture fx = make_fixture();
    MoonApplyRequest request;
    request.config = fx.config;
    request.result = fx.result;
    request.approved_batch_hash = fx.result.batch_hash;

    MoonApplyEngine engine(fx.fake);
    CHECK_MSG(engine.apply(request).status ==
                  MoonApplyReport::Status::Committed,
              "fixture apply must commit");

    // The complete seed multiset of the generated population.
    std::vector<std::uint64_t> expected;
    for (const auto& outcome : fx.result.outcomes) {
        for (const auto& moon : outcome.moons) {
            expected.push_back(moon.moon_seed);
        }
    }
    std::sort(expected.begin(), expected.end());
    CHECK_MSG(!expected.empty(), "fixture must generate moons");

    // Deterministic fixture coverage: this exact population must include at
    // least one seed above the int64 range — the very case that wrapped
    // negative and caused the first real-DB apply failure (MariaDB error
    // 1264, observed 2026-12-16). 7 of the fixture's 11 seeds exceed it.
    std::size_t large_seeds = 0;
    for (const std::uint64_t s : expected) {
        if (s > static_cast<std::uint64_t>(INT64_MAX)) {
            ++large_seeds;
        }
    }
    CHECK_MSG(large_seeds >= 1,
              "fixture must cover seeds above INT64_MAX (regression case)");

    // Every seed-bearing statement must bind Kind::UInt64 with the exact
    // derived value — never a wrapped Integer.
    std::vector<std::uint64_t> seen_lookup;
    std::vector<std::uint64_t> seen_provenance;
    std::vector<std::uint64_t> seen_entry;
    for (const auto& bind : fx.fake.binds) {
        if (bind.sql.find("FROM moon_population_entries") !=
            std::string::npos) {
            CHECK_MSG(bind.params.size() == 2,
                      "entry lookup must carry (run_id, moon_seed)");
            CHECK_MSG(bind.params.size() == 2 &&
                          bind.params[1].kind == DbParam::Kind::UInt64,
                      "entry lookup moon_seed bind must be Kind::UInt64");
            if (bind.params.size() == 2 &&
                bind.params[1].kind == DbParam::Kind::UInt64) {
                seen_lookup.push_back(bind.params[1].uint64);
            }
        } else if (bind.sql.find("INSERT INTO body_provenance") !=
                   std::string::npos) {
            CHECK_MSG(bind.params.size() == 3 &&
                          bind.params[2].kind == DbParam::Kind::UInt64,
                      "provenance body_seed bind must be Kind::UInt64");
            if (bind.params.size() == 3 &&
                bind.params[2].kind == DbParam::Kind::UInt64) {
                seen_provenance.push_back(bind.params[2].uint64);
            }
        } else if (bind.sql.find("INSERT INTO moon_population_entries") !=
                   std::string::npos) {
            CHECK_MSG(bind.params.size() == 7 &&
                          bind.params[3].kind == DbParam::Kind::UInt64,
                      "entry insert moon_seed bind must be Kind::UInt64");
            if (bind.params.size() == 7 &&
                bind.params[3].kind == DbParam::Kind::UInt64) {
                seen_entry.push_back(bind.params[3].uint64);
            }
        }
    }
    std::sort(seen_lookup.begin(), seen_lookup.end());
    std::sort(seen_provenance.begin(), seen_provenance.end());
    std::sort(seen_entry.begin(), seen_entry.end());
    CHECK_MSG(seen_lookup == expected,
              "entry lookup seeds must equal the generated seed multiset");
    CHECK_MSG(seen_provenance == expected,
              "provenance seeds must equal the generated seed multiset");
    CHECK_MSG(seen_entry == expected,
              "entry insert seeds must equal the generated seed multiset");

    // The fake's faithful unsigned storage must round-trip: stored seed
    // cells (decimal text) equal the derived seeds exactly.
    std::vector<std::uint64_t> stored_provenance;
    for (const auto& row : fx.fake.provenance) {
        stored_provenance.push_back(std::stoull(row[3].text));
    }
    std::sort(stored_provenance.begin(), stored_provenance.end());
    CHECK_MSG(stored_provenance == expected,
              "stored body_seed values must round-trip unsigned exactly");
}

// ── 9. Multi-planet system designations (regression: per-system numbering) ─

// Policy §6: "<system>-M<k>" must be UNIQUE within a system
// (uq_bodies_system_designation), so designation numbers continue per
// system across ALL its planets' surviving moons instead of restarting per
// planet. This fixture has two active Jupiter-like planets in one system;
// with per-planet numbering both would claim M01.. and the second planet's
// first moon would collide — observed on the first real-DB apply attempt
// (K1007-013, '14 Her/HD 145675 c/14 Her-M01' conflict).
void test_multi_planet_designations() {
    FakeMoonConnection fake;
    const std::int64_t system_id = fake.seed_system("TestSys");
    fake.seed_planet(system_id, "TestSys b");
    fake.seed_planet(system_id, "TestSys d");

    // Known-good Jupiter-like input shape (as in make_fixture); only the
    // planet designation differs between the two planets.
    constexpr double kG = 6.67430e-11;
    constexpr double kAU = 1.495978707e11;
    constexpr double kSolarMass = 1.98847e30;
    auto jupiter_input = [](std::string_view designation) {
        MoonPlanetInput in;
        in.system_designation = "TestSys";
        in.planet_designation = designation;
        in.has_active_orbit = true;
        in.has_planet_mass = true;
        in.planet_mass_kg = 1.8982e27;
        in.has_planet_radius = true;
        in.planet_radius_m = 6.9911e7;
        in.has_host_mass = true;
        in.host_mass_kg = kSolarMass;
        in.parent_is_single_star = true;
        in.semi_major_axis_m = 5.2 * kAU;
        in.eccentricity = 0.0489;
        in.mu_m3_s2 = kG * (kSolarMass + in.planet_mass_kg);
        in.epoch_game_us = 1'700'000'000'000'000;
        return in;
    };

    MoonConfig config;
    MoonConstants constants;
    constants.gravitational_constant_m3_kg1_s2 = 6.67430e-11;
    constants.earth_mass_kg = 5.9722e24;
    MoonPopulationResult result;
    std::string error;
    CHECK_MSG(generate_moon_population(
                  {jupiter_input("TestSys b"), jupiter_input("TestSys d")},
                  config, constants, result, error),
              "multi-planet generation must succeed: " + error);

    // Deterministic fixture counts (verified by probe): planet b draws 11
    // moons, planet d draws 5 — 16 total, both planets moon-bearing (the
    // collision precondition).
    const std::size_t moons = count_moons(result);
    CHECK_MSG(moons == 16, "two-Jupiter fixture must generate 16 moons");
    CHECK_MSG(result.outcomes.size() == 2 &&
                  result.outcomes[0].moons.size() == 11 &&
                  result.outcomes[1].moons.size() == 5,
              "each fixture planet must generate its probe-verified count");

    // Expected designations in processing order: contiguous per system
    // across both planets (M01..M16).
    std::vector<std::string> expected;
    std::size_t next = 0;
    for (const auto& outcome : result.outcomes) {
        for (std::size_t k = 0; k < outcome.moons.size(); ++k) {
            expected.push_back(
                std::format("TestSys-M{:02d}", ++next));
        }
    }
    std::sort(expected.begin(), expected.end());

    MoonApplyRequest request;
    request.config = config;
    request.result = result;
    request.approved_batch_hash = result.batch_hash;
    MoonApplyEngine engine(fake);
    const MoonApplyReport report = engine.apply(request);
    CHECK_MSG(report.status == MoonApplyReport::Status::Committed,
              std::string("multi-planet apply must commit: ") + report.error);
    CHECK(report.bodies_written == moons);

    std::vector<std::string> designations;
    for (const auto& body : fake.bodies) {
        designations.push_back(body[3].text);
    }
    std::sort(designations.begin(), designations.end());
    CHECK(designations.size() == expected.size());
    for (std::size_t k = 0;
         k < designations.size() && k < expected.size(); ++k) {
        CHECK_MSG(designations[k] == expected[k],
                  "designation must be contiguous per system across "
                  "planets: got '" +
                      designations[k] + "', expected '" + expected[k] + "'");
    }

    // Idempotent reapply under the shared numbering.
    const std::size_t rows_after_first = fake.total_rows();
    const MoonApplyReport again = engine.apply(request);
    CHECK(again.status == MoonApplyReport::Status::Committed);
    CHECK(again.moons_skipped == moons);
    CHECK(fake.total_rows() == rows_after_first);
}

} // namespace

int main() {
    test_authorization_gate();
    test_happy_path();
    test_idempotent_reapply();
    test_conflicts();
    test_missing_parent();
    test_fault_injection();
    test_warning_rows();
    test_uint64_seed_binds();
    test_multi_planet_designations();
    if (g_failures != 0) {
        std::cerr << "kepler_validation_moon_apply: " << g_failures
                  << " of " << g_checks << " checks FAILED\n";
        return 1;
    }
    std::cout << "kepler_validation_moon_apply: PASS (" << g_checks
              << " checks)\n";
    return 0;
}
