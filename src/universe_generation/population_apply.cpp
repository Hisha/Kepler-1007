#include "universe_generation/population_apply.hpp"

#include "catalog/sha256.hpp"
#include "universe_generation/universe_generation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace kepler::universe_generation::population {
namespace {

using catalog::DbParam;
using catalog::DbValue;

struct Work final {
    std::int64_t system_id{0};
    std::int64_t primary_body_id{0};
    SystemInput input;
};

struct Expansion final {
    std::int64_t id{0};
    std::int64_t generation_run_id{0};
    std::uint64_t through{101};
    std::uint64_t requested_target{101};
    std::uint64_t seed{0};
    std::string policy_version;
    std::string config_identity;
};

struct PopulationRun final {
    std::int64_t id{0};
    std::int64_t generation_run_id{0};
    std::uint64_t through{101};
    std::uint64_t target{101};
    std::string config_identity;
};

struct Context final {
    Expansion expansion;
    std::optional<PopulationRun> run;
    GenerationConstants constants;
    Config policy;
    std::uint64_t target{101};
    std::uint64_t completed_through{101};
    std::vector<Work> work;
    std::vector<SystemPopulation> populations;
};

bool finite_positive(double value) {
    return std::isfinite(value) && value > 0.0;
}

std::string batch_hash(std::uint64_t first, std::uint64_t last,
                       std::string_view config_identity,
                       const std::vector<SystemPopulation>& populations);
bool resolve_generation_run(catalog::ICatalogConnection& connection,
                            const Config& policy, std::string_view identity,
                            std::int64_t& run_id, std::string& error_out);

std::optional<std::int64_t> integer(const DbValue& value) {
    if (value.kind == DbValue::Kind::Integer) return value.integer;
    return std::nullopt;
}

std::optional<double> number(const DbValue& value) {
    if (value.kind == DbValue::Kind::Double) return value.number;
    if (value.kind == DbValue::Kind::Integer)
        return static_cast<double>(value.integer);
    return std::nullopt;
}

std::optional<std::string> text(const DbValue& value) {
    if (value.kind == DbValue::Kind::Text) return value.text;
    return std::nullopt;
}

bool query(catalog::ICatalogConnection& connection, std::string_view sql,
           const std::vector<DbParam>& params,
           std::vector<std::vector<DbValue>>& rows,
           std::string& error_out) {
    return connection.query(sql, params, rows, error_out);
}

bool execute(catalog::ICatalogConnection& connection, std::string_view sql,
             const std::vector<DbParam>& params,
             std::int64_t* last_insert_id, std::string& error_out) {
    std::int64_t ignored = 0;
    return connection.execute(sql, params,
                              last_insert_id ? *last_insert_id : ignored,
                              error_out);
}

bool query_one(catalog::ICatalogConnection& connection, std::string_view sql,
               const std::vector<DbParam>& params,
               std::vector<DbValue>& row_out, std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, sql, params, rows, error_out)) return false;
    if (rows.size() != 1) {
        error_out = "population preflight expected exactly one database row";
        return false;
    }
    row_out = std::move(rows.front());
    return true;
}

bool verify_migration_history(catalog::ICatalogConnection& connection,
                              std::string& error_out) {
    static constexpr std::array<std::string_view, 12> kNames{
        "foundation", "bodies_and_orbits_core", "provenance_and_clock",
        "orbit_solutions", "orbit_element_provenance",
        "orbit_scientific_warnings", "catalog_eligibility",
        "orbit_apply_ledger", "moon_population", "universe_expansion",
        "synthetic_population", "asteroid_fields"};
    static constexpr std::array<std::string_view, 12> kHashes{
        "1fd74db2dac48eac7bf61143e37dcf2d2b73b1af54321c907848416ef4b2af2f",
        "94994b67d6670ff2e9a03a243d1af26dc92fed26c9bf4a1a854c204da062da62",
        "3994a8174924740913a9e069424f412cd6fdc4cf3b02e7c8c5b09ec29aa1340d",
        "ca63e51526ac3f80fdfab457babe2575d44328b7e8766346db9d333d2919caed",
        "0903efc49f57b846da75be6ca48eccc44e1f092bd5f3c4910d4c60a30ee36690",
        "0a8f4b7bf96e40f0114ed6e71fb5ec05b29fd2b108ac2a3762cbfb33afeb544a",
        "3a63e28395f7d05839f0c5c84090832cf394f2b9f802158b3ec76d8e39f5d980",
        "3c2f86a61b72c757efb9861f740d437be88128506a269ae20698b29e709f5fa6",
        "bcf1bda7b87b1a2bf701a158c12166a9d536e98910d4e27634b7bb1ebefe0110",
        "9456e4da56f9be656991f1820af30749f9264d599de45eb81207fc36a7984a7c",
        "910b07247e6603829f22bfc07f9462348602686955bbc06dd4e6c19a7df04f83",
        "89e461197325a0f36ad3269c502daa9a08bdca723660b218511e750970bffc7f"};
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT version, name, checksum_hex FROM schema_migrations "
               "ORDER BY version",
               {}, rows, error_out)) {
        return false;
    }
    if (rows.size() != kNames.size()) {
        error_out = "schema history must contain exactly V001-V012";
        return false;
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].size() != 3 || !integer(rows[i][0]) ||
            !text(rows[i][1]) || !text(rows[i][2]) ||
            *integer(rows[i][0]) != static_cast<std::int64_t>(i + 1) ||
            *text(rows[i][1]) != kNames[i] ||
            *text(rows[i][2]) != kHashes[i]) {
            error_out = "schema migration checksum/name mismatch at version " +
                        std::to_string(i + 1);
            return false;
        }
    }
    return true;
}

bool verify_database_identity(catalog::ICatalogConnection& connection,
                              std::string& error_out) {
    std::vector<DbValue> row;
    if (!query_one(connection, "SELECT DATABASE()", {}, row, error_out) ||
        row.size() != 1 || !text(row[0]) || *text(row[0]) != "kepler1007") {
        if (error_out.empty())
            error_out = "connected database must be local kepler1007";
        return false;
    }
    return verify_migration_history(connection, error_out);
}

bool verify_observed_cardinality(catalog::ICatalogConnection& connection,
                                 std::string& error_out) {
    static constexpr std::array<std::pair<std::string_view, std::int64_t>, 7>
        kChecks{{
            {"SELECT COUNT(*) FROM systems s WHERE NOT EXISTS "
             "(SELECT 1 FROM universe_system_generation u "
             "WHERE u.system_id = s.system_id)",
             101},
            {"SELECT COUNT(*) FROM celestial_bodies b "
             "JOIN body_provenance p ON p.body_id = b.body_id "
             "WHERE b.type_key = 'planet' AND p.origin = 'catalog'",
             215},
            {"SELECT COUNT(*) FROM moon_population_entries e "
             "JOIN celestial_bodies b ON b.body_id = e.body_id "
             "JOIN generation_runs g ON g.run_id = e.generation_run_id "
             "WHERE b.type_key = 'moon' AND g.generator_key = 'moon-populate'",
             617},
            {"SELECT COUNT(*) FROM orbits o "
             "JOIN celestial_bodies b ON b.body_id = o.body_id "
             "JOIN body_provenance p ON p.body_id = b.body_id "
             "WHERE b.type_key = 'planet' AND p.origin = 'catalog'",
             211},
            {"SELECT COUNT(*) FROM orbit_solutions WHERE lifecycle_status = 'draft'",
             2},
            {"SELECT COUNT(*) FROM catalog_observations", 7679},
            {"SELECT COUNT(*) FROM catalog_sources", 1},
        }};
    for (const auto& [sql, expected] : kChecks) {
        std::vector<DbValue> row;
        if (!query_one(connection, sql, {}, row, error_out) ||
            row.size() != 1 || !integer(row[0]) ||
            *integer(row[0]) != expected) {
            if (error_out.empty())
                error_out = "pinned observed baseline cardinality mismatch";
            return false;
        }
    }
    return true;
}

bool load_constants(catalog::ICatalogConnection& connection, Config& policy,
                    GenerationConstants& constants,
                    std::string& error_out) {
    static constexpr std::array<std::string_view, 8> kKeys{
        "gravitational_constant", "solar_mass_kg", "solar_radius_m",
        "earth_mass_kg", "astronomical_unit_m", "solar_luminosity_w",
        "stefan_boltzmann_w_m2_k4", "solar_effective_temperature_k"};
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT constant_key, value FROM game_constants "
               "WHERE constant_key IN (?, ?, ?, ?, ?, ?, ?, ?) ORDER BY constant_key",
               {DbParam::make_text(std::string(kKeys[0])),
                DbParam::make_text(std::string(kKeys[1])),
                DbParam::make_text(std::string(kKeys[2])),
                DbParam::make_text(std::string(kKeys[3])),
                DbParam::make_text(std::string(kKeys[4])),
                DbParam::make_text(std::string(kKeys[5])),
                DbParam::make_text(std::string(kKeys[6])),
                DbParam::make_text(std::string(kKeys[7]))},
               rows, error_out)) {
        return false;
    }
    std::map<std::string, double> values;
    for (const auto& row : rows) {
        if (row.size() != 2 || !text(row[0]) || !number(row[1])) {
            error_out = "invalid generation constant row";
            return false;
        }
        values.emplace(*text(row[0]), *number(row[1]));
    }
    if (values.size() != kKeys.size()) {
        error_out = "required generation constants are missing";
        return false;
    }
    static constexpr std::array<std::pair<std::string_view, double>, 8>
        kExpected{{
            {"gravitational_constant", 6.67430e-11},
            {"solar_mass_kg", 1.98847e30},
            {"solar_radius_m", 6.957e8},
            {"earth_mass_kg", 5.9722e24},
            {"astronomical_unit_m", 1.495978707e11},
            {"solar_luminosity_w", 3.828e26},
            {"stefan_boltzmann_w_m2_k4", 5.670374419e-8},
            {"solar_effective_temperature_k", 5772.0},
        }};
    for (const auto& [key, expected] : kExpected) {
        if (values.at(std::string(key)) != expected) {
            error_out = "pinned game constant changed: " + std::string(key);
            return false;
        }
    }
    constants.gravitational_constant_m3_kg1_s2 =
        values.at("gravitational_constant");
    constants.solar_mass_kg = values.at("solar_mass_kg");
    constants.solar_radius_m = values.at("solar_radius_m");
    constants.earth_mass_kg = values.at("earth_mass_kg");
    constants.astronomical_unit_m = values.at("astronomical_unit_m");
    constants.solar_luminosity_w = values.at("solar_luminosity_w");
    policy.stefan_boltzmann_w_m2_k4 =
        values.at("stefan_boltzmann_w_m2_k4");
    policy.solar_effective_temperature_k =
        values.at("solar_effective_temperature_k");
    if (!constants.validate(error_out)) return false;
    if (!std::isfinite(policy.stefan_boltzmann_w_m2_k4) ||
        !std::isfinite(policy.solar_effective_temperature_k) ||
        policy.stefan_boltzmann_w_m2_k4 <= 0.0 ||
        policy.solar_effective_temperature_k <= 0.0) {
        error_out = "generation constants contain invalid stellar proxy values";
        return false;
    }

    std::vector<std::vector<DbValue>> clock_rows;
    if (!query(connection,
               "SELECT epoch_game_us FROM simulation_clock WHERE clock_id = 1",
               {}, clock_rows, error_out)) {
        return false;
    }
    if (clock_rows.empty()) {
        // A newly rebuilt pre-LIVE database may not yet have initialized the
        // runtime clock. Generated Keplerian elements use the documented
        // epoch zero until a clock row exists; this stage never initializes
        // or mutates runtime clock state.
        policy.epoch_game_us = 0;
    } else if (clock_rows.size() != 1 || clock_rows[0].size() != 1 ||
               !integer(clock_rows[0][0]) || *integer(clock_rows[0][0]) < 0) {
        error_out = "simulation epoch is invalid";
        return false;
    } else {
        policy.epoch_game_us = *integer(clock_rows[0][0]);
    }
    return true;
}

bool load_expansion(catalog::ICatalogConnection& connection,
                    Expansion& expansion, std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT expansion_id, generator_version, policy_version, seed, "
               "config_identity, baseline_count, completed_through, "
               "requested_target, generation_run_id FROM universe_expansions "
               "WHERE generator_key = 'universe-expand'",
               {}, rows, error_out)) {
        return false;
    }
    if (rows.size() != 1 || rows[0].size() != 9) {
        error_out = "exactly one V010 universe expansion is required";
        return false;
    }
    const auto& row = rows[0];
    if (!integer(row[0]) || !text(row[1]) || !text(row[2]) ||
        !integer(row[3]) || !text(row[4]) || !integer(row[5]) ||
        !integer(row[6]) || !integer(row[7]) || !integer(row[8]) ||
        *text(row[1]) != universe_generation::kGeneratorVersion ||
        *integer(row[5]) != 101 || *integer(row[6]) < 101 ||
        *integer(row[7]) < *integer(row[6])) {
        error_out = "V010 expansion identity or checkpoint is inconsistent";
        return false;
    }
    universe_generation::Config v1_config;
    v1_config.seed = static_cast<std::uint64_t>(*integer(row[3]));
    v1_config.policy_version = *text(row[2]);
    if (v1_config.identity() != *text(row[4])) {
        error_out = "V010 expansion configuration identity is inconsistent";
        return false;
    }
    expansion.id = *integer(row[0]);
    expansion.generation_run_id = *integer(row[8]);
    expansion.seed = static_cast<std::uint64_t>(*integer(row[3]));
    expansion.policy_version = *text(row[2]);
    expansion.config_identity = *text(row[4]);
    expansion.through = static_cast<std::uint64_t>(*integer(row[6]));
    expansion.requested_target = static_cast<std::uint64_t>(*integer(row[7]));

    std::vector<DbValue> counts;
    if (!query_one(connection,
                   "SELECT COUNT(*) FROM universe_system_generation "
                   "WHERE expansion_id = ?",
                   {DbParam::make_integer(expansion.id)}, counts, error_out) ||
        counts.size() != 1 || !integer(counts[0]) ||
        *integer(counts[0]) != static_cast<std::int64_t>(expansion.through - 101)) {
        if (error_out.empty())
            error_out = "V010 mapping count disagrees with expansion checkpoint";
        return false;
    }
    std::vector<DbValue> total;
    if (!query_one(connection, "SELECT COUNT(*) FROM systems", {}, total,
                   error_out) ||
        total.size() != 1 || !integer(total[0]) ||
        *integer(total[0]) != static_cast<std::int64_t>(expansion.through)) {
        if (error_out.empty())
            error_out = "system count disagrees with V010 expansion checkpoint";
        return false;
    }
    return true;
}

bool load_population_run(catalog::ICatalogConnection& connection,
                         const Expansion& expansion, const Config& policy,
                         const GenerationConstants& constants,
                         PopulationRun& run, bool& found,
                         std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT population_run_id, generation_run_id, generator_key, "
               "generator_version, policy_version, seed, config_identity, "
               "completed_through, requested_target, status "
               "FROM synthetic_population_runs WHERE expansion_id = ? "
               "ORDER BY population_run_id",
               {DbParam::make_integer(expansion.id)}, rows, error_out)) {
        return false;
    }
    if (rows.size() > 1) {
        error_out = "multiple v2 population runs for this V010 expansion conflict";
        return false;
    }
    found = !rows.empty();
    if (!found) return true;
    const auto& row = rows.front();
    if (row.size() != 10 || !integer(row[0]) || !integer(row[1]) ||
        !text(row[2]) || !text(row[3]) || !text(row[4]) ||
        !integer(row[5]) || !text(row[6]) || !integer(row[7]) ||
        !integer(row[8]) || !text(row[9]) || *integer(row[5]) < 0 ||
        *integer(row[7]) < 101 || *integer(row[8]) < *integer(row[7])) {
        error_out = "malformed v2 population run ledger";
        return false;
    }
    run.id = *integer(row[0]);
    run.generation_run_id = *integer(row[1]);
    run.through = static_cast<std::uint64_t>(*integer(row[7]));
    run.target = static_cast<std::uint64_t>(*integer(row[8]));
    run.config_identity = *text(row[6]);
    if (*text(row[2]) != kGeneratorKey ||
        *text(row[3]) != kAlgorithmVersion ||
        *text(row[4]) != policy.policy_version ||
        static_cast<std::uint64_t>(*integer(row[5])) != policy.seed ||
        *text(row[9]) == "failed" ||
        run.config_identity != policy.identity(constants)) {
        error_out = "v2 seed/policy/constants conflict with the durable population run";
        return false;
    }
    if (run.through > expansion.through) {
        error_out = "v2 population checkpoint exceeds the V010 expansion";
        return false;
    }
    std::vector<DbValue> generation;
    if (!query_one(
            connection,
            "SELECT generator_key, generator_version, seed, parameters "
            "FROM generation_runs WHERE run_id = ?",
            {DbParam::make_integer(run.generation_run_id)}, generation,
            error_out) ||
        generation.size() != 4 || !text(generation[0]) ||
        !text(generation[1]) || !integer(generation[2]) ||
        !text(generation[3]) || *text(generation[0]) != kGeneratorKey ||
        *text(generation[1]) != kAlgorithmVersion ||
        static_cast<std::uint64_t>(*integer(generation[2])) != policy.seed ||
        *text(generation[3]) != std::format(
                                   "{{\"config_identity\":\"{}\","
                                   "\"policy_version\":\"{}\",\"seed\":{}}}",
                                   run.config_identity, policy.policy_version,
                                   policy.seed)) {
        if (error_out.empty())
            error_out = "v2 generation_runs identity conflicts with population ledger";
        return false;
    }
    return true;
}

bool load_batch(catalog::ICatalogConnection& connection,
                const Expansion& expansion, std::uint64_t first,
                std::uint64_t last, const Config& policy,
                const GenerationConstants& constants,
                std::vector<Work>& work_out,
                std::vector<SystemPopulation>& populations_out,
                std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT s.system_id, u.system_ordinal, u.stable_key, "
               "u.canonical_hash, b.body_id, b.mass_kg, b.radius_m, "
               "b.temperature_k FROM universe_system_generation u "
               "JOIN systems s ON s.system_id = u.system_id "
               "JOIN celestial_bodies b ON b.system_id = s.system_id "
               "AND b.local_designation = CONCAT(u.stable_key, '-A') "
               "AND b.type_key = 'star' "
               "WHERE u.expansion_id = ? AND u.system_ordinal BETWEEN ? AND ? "
               "ORDER BY u.system_ordinal",
               {DbParam::make_integer(expansion.id), DbParam::make_uint64(first),
                DbParam::make_uint64(last)},
               rows, error_out)) {
        return false;
    }
    if (rows.size() != last - first + 1) {
        error_out = "V010 batch has a missing or duplicate stable system mapping";
        return false;
    }
    universe_generation::Config v1_config;
    v1_config.seed = expansion.seed;
    v1_config.policy_version = expansion.policy_version;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        if (row.size() != 8 || !integer(row[0]) || !integer(row[1]) ||
            !text(row[2]) || !text(row[3]) || !integer(row[4]) ||
            !number(row[5]) || !number(row[6]) || !number(row[7])) {
            error_out = "malformed V010 system/star input row";
            return false;
        }
        const auto ordinal = static_cast<std::uint64_t>(*integer(row[1]));
        if (ordinal != first + i) {
            error_out = "V010 system mapping is not contiguous";
            return false;
        }
        const auto v1 = universe_generation::generate_system(ordinal, v1_config);
        if (v1.stable_key != *text(row[2]) ||
            v1.canonical_hash != *text(row[3]) ||
            v1.star_mass_kg != *number(row[5]) ||
            v1.star_radius_m != *number(row[6]) ||
            v1.star_temperature_k != *number(row[7])) {
            error_out = "V010 synthetic star content changed at ordinal " +
                        std::to_string(ordinal);
            return false;
        }
        SystemInput input{ordinal, *text(row[2]), *text(row[3]), *number(row[5]),
                          *number(row[6]), *number(row[7])};
        SystemPopulation population;
        if (!generate_system_population(input, policy, constants, population,
                                        error_out)) {
            error_out = "pure population generation failed at " + input.stable_key +
                        ": " + error_out;
            return false;
        }
        work_out.push_back(
            Work{*integer(row[0]), *integer(row[4]), std::move(input)});
        populations_out.push_back(std::move(population));
    }
    return true;
}

bool verify_completed_population(catalog::ICatalogConnection& connection,
                                 const Expansion& expansion,
                                 const PopulationRun& run,
                                 const Config& policy,
                                 const GenerationConstants& constants,
                                 std::string& error_out) {
    std::uint64_t next = 102;
    while (next <= run.through) {
        std::vector<DbValue> row;
        if (!query_one(
                connection,
                "SELECT first_ordinal, last_ordinal, system_count, "
                "canonical_hash FROM synthetic_population_batches "
                "WHERE population_run_id = ? AND first_ordinal = ?",
                {DbParam::make_integer(run.id), DbParam::make_uint64(next)},
                row, error_out) ||
            row.size() != 4 || !integer(row[0]) || !integer(row[1]) ||
            !integer(row[2]) || !text(row[3])) {
            if (error_out.empty())
                error_out = "population batch ledger has a gap or malformed row";
            return false;
        }
        const auto first = static_cast<std::uint64_t>(*integer(row[0]));
        const auto last = static_cast<std::uint64_t>(*integer(row[1]));
        const auto count = static_cast<std::uint64_t>(*integer(row[2]));
        if (first != next || last < first || last > run.through ||
            count != last - first + 1 || count > 4096) {
            error_out = "population batch range is inconsistent with checkpoint";
            return false;
        }
        std::vector<Work> work;
        std::vector<SystemPopulation> populations;
        if (!load_batch(connection, expansion, first, last, policy, constants,
                        work, populations, error_out)) {
            return false;
        }
        std::vector<std::vector<DbValue>> stored;
        if (!query(connection,
                   "SELECT system_ordinal, stable_key, canonical_hash "
                   "FROM synthetic_system_populations "
                   "WHERE population_run_id = ? AND system_ordinal "
                   "BETWEEN ? AND ? ORDER BY system_ordinal",
                   {DbParam::make_integer(run.id),
                    DbParam::make_uint64(first), DbParam::make_uint64(last)},
                   stored, error_out)) {
            return false;
        }
        if (stored.size() != populations.size()) {
            error_out = "completed population systems are missing or duplicated";
            return false;
        }
        for (std::size_t i = 0; i < stored.size(); ++i) {
            if (stored[i].size() != 3 || !integer(stored[i][0]) ||
                !text(stored[i][1]) || !text(stored[i][2]) ||
                static_cast<std::uint64_t>(*integer(stored[i][0])) !=
                    populations[i].ordinal ||
                *text(stored[i][1]) != populations[i].stable_key ||
                *text(stored[i][2]) != populations[i].canonical_hash) {
                error_out = "completed v2 canonical content conflicts at " +
                            populations[i].stable_key;
                return false;
            }
        }
        if (batch_hash(first, last, run.config_identity, populations) !=
            *text(row[3])) {
            error_out = "completed population batch hash does not recompute";
            return false;
        }
        next = last + 1;
    }
    if (next != run.through + 1) {
        error_out = "population batch ledger does not reach its checkpoint";
        return false;
    }
    return true;
}

bool prepare_context(catalog::ICatalogConnection& connection,
                     const ApplyRequest& request, Context& context,
                     std::string& error_out) {
    context.policy = request.policy;
    if (!context.policy.validate(error_out)) return false;
    if (request.batch_size < 1 || request.batch_size > 4096) {
        error_out = "population batch_size must be in [1, 4096]";
        return false;
    }
    if (request.target_system_count > 1'000'000) {
        error_out = "population target_system_count must be <= 1000000";
        return false;
    }
    if (!verify_database_identity(connection, error_out) ||
        !verify_observed_cardinality(connection, error_out) ||
        !load_expansion(connection, context.expansion, error_out) ||
        !load_constants(connection, context.policy, context.constants,
                        error_out)) {
        return false;
    }
    bool found_run = false;
    PopulationRun existing;
    if (!load_population_run(connection, context.expansion, context.policy,
                             context.constants, existing, found_run,
                             error_out)) {
        return false;
    }
    context.target = request.target_system_count == 0
                         ? context.expansion.requested_target
                         : request.target_system_count;
    if (context.target < 101 || context.target > 1'000'000 ||
        context.target > context.expansion.through ||
        context.target > context.expansion.requested_target) {
        error_out =
            "population target must be within the completed V010 expansion";
        return false;
    }
    context.completed_through = found_run ? existing.through : 101;
    if (context.target < context.completed_through ||
        (found_run && context.target < existing.target)) {
        error_out = "population target cannot shrink an existing completion run";
        return false;
    }
    if (found_run) context.run = existing;

    if (found_run && context.completed_through > 101) {
        if (!verify_completed_population(connection, context.expansion,
                                         existing, context.policy,
                                         context.constants, error_out)) {
            return false;
        }
    }

    if (context.completed_through >= context.target) return true;
    const std::uint64_t first = context.completed_through + 1;
    const std::uint64_t last = std::min<std::uint64_t>(
        context.target,
        context.completed_through +
            static_cast<std::uint64_t>(request.batch_size));
    if (!load_batch(connection, context.expansion, first, last, context.policy,
                    context.constants, context.work, context.populations,
                    error_out)) {
        return false;
    }
    return true;
}

std::string batch_hash(std::uint64_t first, std::uint64_t last,
                       std::string_view config_identity,
                       const std::vector<SystemPopulation>& populations) {
    std::string text = "k1007-synthetic-population-batch-v1\n";
    text += std::format("config_identity={}\nfirst_ordinal={}\nlast_ordinal={}\n",
                        config_identity, first, last);
    for (const auto& population : populations) {
        text += std::format("{}|{}\n", population.stable_key,
                            population.canonical_hash);
    }
    return catalog::Sha256::hex_of(text);
}

std::string body_hash(const Body& body) {
    std::string text = std::format(
        "stable_key={}\nrole={}\nseed={}\nconfidence={}\nmass_kg={}\n"
        "radius_m={}\ntemperature_k={}\nluminosity_w={}\nspectral={}\n"
        "planet_class={}\ndensity_kg_m3={}\neq_temperature_k={}\n",
        body.stable_key, to_string(body.role), body.body_seed,
        body.confidence_tier, body.mass_kg, body.radius_m, body.temperature_k,
        body.luminosity_w, body.spectral_class, to_string(body.planet_class),
        body.assumed_density_kg_m3,
        body.equilibrium_temperature_k
            ? std::format("{}", *body.equilibrium_temperature_k)
            : std::string("<none>"));
    if (body.orbit) {
        const Orbit& o = *body.orbit;
        text += std::format(
            "parent={}\na_m={}\ne={}\ni={}\nnode={}\nperi={}\nanomaly={}\n"
            "epoch={}\nmu={}\nperiod={}\n",
            o.parent_key, o.semi_major_axis_m, o.eccentricity,
            o.inclination_deg, o.longitude_ascending_node_deg,
            o.argument_periapsis_deg, o.mean_anomaly_at_epoch_deg,
            o.epoch_game_us, o.mu_m3_s2, o.period_seconds);
    }
    for (const auto& warning : body.warnings)
        text += std::format("warning={}\n", warning);
    return catalog::Sha256::hex_of(text);
}

std::string role_type(BodyRole role) {
    switch (role) {
    case BodyRole::PrimaryStar:
    case BodyRole::SecondaryStar: return "star";
    case BodyRole::Barycenter: return "barycenter";
    case BodyRole::Planet: return "planet";
    }
    return "planet";
}

std::string body_model_label(const Body& body) {
    switch (body.role) {
    case BodyRole::PrimaryStar: return "v1_primary_luminosity_derived";
    case BodyRole::SecondaryStar: return "main_sequence_proxy_v1";
    case BodyRole::Barycenter: return "binary_barycenter_v1";
    case BodyRole::Planet:
        return "planet_" + std::string(to_string(body.planet_class)) +
               "_density_proxy_v1";
    }
    return "unknown";
}

bool prepare_context(catalog::ICatalogConnection& connection,
                     const ApplyRequest& request, Context& context,
                     std::string& error_out);
bool rollback(catalog::ICatalogConnection& connection, std::string& error_out,
             std::string reason);
bool persist_system(catalog::ICatalogConnection& connection,
                    std::int64_t population_run_id,
                    std::int64_t expansion_id,
                    std::int64_t generation_run_id, const Work& work,
                    const SystemPopulation& population,
                    std::size_t& body_count, std::size_t& orbit_count,
                    std::string& error_out);

} // namespace

ApplyReport apply_population(catalog::ICatalogConnection& connection,
                             const ApplyRequest& request) {
    ApplyReport report;
    Context context;
    if (!prepare_context(connection, request, context, report.error)) {
        return report;
    }
    report.config_identity = context.policy.identity(context.constants);
    report.completed_through = context.completed_through;
    report.requested_target = context.target;
    if (context.completed_through >= context.target) {
        report.preview_only = !request.apply_authorized;
        report.committed = request.apply_authorized;
        report.idempotent = true;
        return report;
    }

    report.first_ordinal = context.completed_through + 1;
    report.last_ordinal = report.first_ordinal +
                           static_cast<std::uint64_t>(context.populations.size()) -
                           1;
    report.systems_evaluated = context.populations.size();
    report.peak_batch_systems = context.populations.size();
    report.batch_hash = batch_hash(report.first_ordinal, report.last_ordinal,
                                   report.config_identity,
                                   context.populations);
    if (!request.apply_authorized) return report;
    report.preview_only = false;
    if (request.approved_batch_hash.empty() ||
        request.approved_batch_hash != report.batch_hash) {
        report.error = "approved batch hash is absent or does not match preview";
        return report;
    }

    if (!connection.begin(report.error)) return report;
    auto fail = [&](std::string reason) {
        rollback(connection, report.error, std::move(reason));
        return report;
    };

    std::vector<DbValue> lock_row;
    if (!query_one(
            connection,
            "SELECT completed_through FROM universe_expansions "
            "WHERE expansion_id = ? FOR UPDATE",
            {DbParam::make_integer(context.expansion.id)}, lock_row,
            report.error) ||
        lock_row.size() != 1 || !integer(lock_row[0]) ||
        static_cast<std::uint64_t>(*integer(lock_row[0])) !=
            context.expansion.through) {
        return fail("V010 expansion changed after population preview");
    }

    std::int64_t population_run_id = 0;
    std::int64_t generation_run_id = 0;
    std::uint64_t current_through = 101;
    if (context.run) {
        std::vector<DbValue> current;
        if (!query_one(
                connection,
                "SELECT population_run_id, generation_run_id, "
                "completed_through, config_identity FROM "
                "synthetic_population_runs WHERE population_run_id = ? "
                "FOR UPDATE",
                {DbParam::make_integer(context.run->id)}, current,
                report.error) ||
            current.size() != 4 || !integer(current[0]) ||
            !integer(current[1]) || !integer(current[2]) || !text(current[3]) ||
            *text(current[3]) != report.config_identity) {
            return fail("population ledger changed after preview");
        }
        population_run_id = *integer(current[0]);
        generation_run_id = *integer(current[1]);
        current_through = static_cast<std::uint64_t>(*integer(current[2]));
        if (current_through != context.completed_through) {
            return fail("population checkpoint advanced after preview");
        }
        if (!execute(
                connection,
                "UPDATE synthetic_population_runs SET requested_target = ? "
                "WHERE population_run_id = ? AND requested_target <= ?",
                {DbParam::make_uint64(context.target),
                 DbParam::make_integer(population_run_id),
                 DbParam::make_uint64(context.target)},
                nullptr, report.error)) {
            return fail("failed to advance requested population target");
        }
    } else {
        std::vector<std::vector<DbValue>> existing_runs;
        if (!query(
                connection,
                "SELECT population_run_id FROM synthetic_population_runs "
                "WHERE expansion_id = ? FOR UPDATE",
                {DbParam::make_integer(context.expansion.id)}, existing_runs,
                report.error)) {
            return fail("failed to recheck population-run uniqueness");
        }
        if (!existing_runs.empty()) {
            return fail("a population run appeared after preview");
        }
        if (!resolve_generation_run(connection, context.policy,
                                    report.config_identity, generation_run_id,
                                    report.error)) {
            return fail("failed to create generation run: " + report.error);
        }
        if (!execute(
                connection,
                "INSERT INTO synthetic_population_runs "
                "(expansion_id, generation_run_id, generator_key, "
                "generator_version, policy_version, seed, config_identity, "
                "baseline_count, requested_target, completed_through, status) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, 101, ?, 101, 'running')",
                {DbParam::make_integer(context.expansion.id),
                 DbParam::make_integer(generation_run_id),
                 DbParam::make_text(kGeneratorKey),
                 DbParam::make_text(kAlgorithmVersion),
                 DbParam::make_text(context.policy.policy_version),
                 DbParam::make_uint64(context.policy.seed),
                 DbParam::make_text(report.config_identity),
                 DbParam::make_uint64(context.target)},
                &population_run_id, report.error)) {
            return fail("failed to create population run: " + report.error);
        }
    }

    for (std::size_t i = 0; i < context.work.size(); ++i) {
        if (!persist_system(connection, population_run_id,
                            context.expansion.id, generation_run_id,
                            context.work[i], context.populations[i],
                            report.bodies_created, report.orbits_created,
                            report.error)) {
            return fail("system population failed at " +
                        context.populations[i].stable_key + ": " +
                        report.error);
        }
    }
    if (!execute(
            connection,
            "INSERT INTO synthetic_population_batches "
            "(population_run_id, first_ordinal, last_ordinal, system_count, "
            "canonical_hash) VALUES (?, ?, ?, ?, ?)",
            {DbParam::make_integer(population_run_id),
             DbParam::make_uint64(report.first_ordinal),
             DbParam::make_uint64(report.last_ordinal),
             DbParam::make_uint64(context.populations.size()),
             DbParam::make_text(report.batch_hash)},
            nullptr, report.error)) {
        return fail("failed to record population batch: " + report.error);
    }
    const std::string status =
        report.last_ordinal == context.target ? "completed" : "running";
    if (!execute(
            connection,
            "UPDATE synthetic_population_runs SET completed_through = ?, "
            "requested_target = ?, status = ? WHERE population_run_id = ? "
            "AND completed_through = ?",
            {DbParam::make_uint64(report.last_ordinal),
             DbParam::make_uint64(context.target), DbParam::make_text(status),
             DbParam::make_integer(population_run_id),
             DbParam::make_uint64(context.completed_through)},
            nullptr, report.error) ||
        !execute(
            connection,
            "UPDATE generation_runs SET status = ?, completed_at = "
            "IF(? = 'completed', CURRENT_TIMESTAMP(6), NULL) WHERE run_id = ?",
            {DbParam::make_text(status), DbParam::make_text(status),
             DbParam::make_integer(generation_run_id)},
            nullptr, report.error)) {
        return fail("failed to advance v2 completion checkpoint: " +
                    report.error);
    }

    if (!connection.commit(report.error)) {
        const std::string commit_error = report.error;
        std::vector<DbValue> durable;
        std::string reconcile_error;
        const bool reconciled =
            query_one(connection,
                      "SELECT b.canonical_hash, r.completed_through "
                      "FROM synthetic_population_batches b "
                      "JOIN synthetic_population_runs r "
                      "ON r.population_run_id = b.population_run_id "
                      "WHERE b.population_run_id = ? AND b.first_ordinal = ?",
                      {DbParam::make_integer(population_run_id),
                       DbParam::make_uint64(report.first_ordinal)},
                      durable, reconcile_error) &&
            durable.size() == 2 && text(durable[0]) &&
            *text(durable[0]) == report.batch_hash && integer(durable[1]) &&
            static_cast<std::uint64_t>(*integer(durable[1])) >=
                report.last_ordinal;
        if (!reconciled) {
            report.error =
                "population commit outcome is unknown; no replay was attempted: " +
                commit_error + (reconcile_error.empty()
                                    ? std::string{}
                                    : " (reconcile failed: " + reconcile_error +
                                          ")");
            return report;
        }
    }
    report.committed = true;
    report.completed_through = report.last_ordinal;
    report.batches_committed = 1;
    report.idempotent = false;
    if (request.fault_after_commits == 1) {
        report.error =
            "injected interruption after committed population batch; resume from " +
            std::to_string(report.completed_through + 1);
        return report;
    }
    return report;
}

namespace {

bool rollback(catalog::ICatalogConnection& connection, std::string& error_out,
             std::string reason) {
    std::string rollback_error;
    if (!connection.rollback(rollback_error)) {
        error_out = std::move(reason) + "; rollback failed: " + rollback_error;
    } else {
        error_out = std::move(reason);
    }
    return false;
}

bool count_is_zero(catalog::ICatalogConnection& connection,
                   std::string_view sql, const std::vector<DbParam>& params,
                   std::string& error_out) {
    std::vector<DbValue> row;
    if (!query_one(connection, sql, params, row, error_out) ||
        row.size() != 1 || !integer(row[0])) {
        if (error_out.empty()) error_out = "database conflict count is invalid";
        return false;
    }
    if (*integer(row[0]) != 0) {
        error_out = "pre-existing natural-key row conflicts with synthetic population";
        return false;
    }
    return true;
}

std::string parameter_json(const Config& policy,
                           std::string_view identity) {
    return std::format(
        "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\",\"seed\":{}}}",
        identity, policy.policy_version, policy.seed);
}

bool resolve_generation_run(catalog::ICatalogConnection& connection,
                            const Config& policy, std::string_view identity,
                            std::int64_t& run_id, std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT run_id, parameters FROM generation_runs "
               "WHERE generator_key = ? AND generator_version = ? AND seed = ?",
               {DbParam::make_text(kGeneratorKey),
                DbParam::make_text(kAlgorithmVersion),
                DbParam::make_uint64(policy.seed)},
               rows, error_out)) {
        return false;
    }
    const std::string parameters = parameter_json(policy, identity);
    if (!rows.empty()) {
        if (rows.size() != 1 || rows[0].size() != 2 ||
            !integer(rows[0][0]) || !text(rows[0][1]) ||
            *text(rows[0][1]) != parameters) {
            error_out = "existing generation_runs identity conflicts with the v2 config";
            return false;
        }
        error_out =
            "orphan generation_runs row has no matching population ledger";
        return false;
    }
    return execute(connection,
                   "INSERT INTO generation_runs (generator_key, "
                   "generator_version, seed, parameters, status) "
                   "VALUES (?, ?, ?, ?, 'running')",
                   {DbParam::make_text(kGeneratorKey),
                    DbParam::make_text(kAlgorithmVersion),
                    DbParam::make_uint64(policy.seed),
                    DbParam::make_text(parameters)},
                   &run_id, error_out);
}

bool insert_warning(catalog::ICatalogConnection& connection,
                    std::int64_t population_run_id,
                    std::int64_t system_population_id,
                    const std::optional<std::string>& body_key,
                    std::string_view code, std::string_view context,
                    std::string& error_out) {
    return execute(
        connection,
        "INSERT INTO synthetic_population_warnings "
        "(population_run_id, system_population_id, stable_body_key, "
        "warning_code, warning_context) VALUES (?, ?, ?, ?, ?)",
        {DbParam::make_integer(population_run_id),
         DbParam::make_integer(system_population_id),
         body_key ? DbParam::make_text(*body_key) : DbParam::null(),
         DbParam::make_text(std::string(code)),
         context.empty() ? DbParam::null()
                         : DbParam::make_text(std::string(context))},
        nullptr, error_out);
}

struct ElementValue {
    std::string_view key;
    std::string value;
};

std::array<ElementValue, 8> orbit_elements(const Orbit& orbit) {
    return {{
        {"semi_major_axis_m", std::format("{}", orbit.semi_major_axis_m)},
        {"eccentricity", std::format("{}", orbit.eccentricity)},
        {"inclination_deg", std::format("{}", orbit.inclination_deg)},
        {"lon_asc_node_deg",
         std::format("{}", orbit.longitude_ascending_node_deg)},
        {"arg_periapsis_deg", std::format("{}", orbit.argument_periapsis_deg)},
        {"mean_anomaly_at_epoch_deg",
         std::format("{}", orbit.mean_anomaly_at_epoch_deg)},
        {"epoch_game_us", std::to_string(orbit.epoch_game_us)},
        {"mu_m3_s2", std::format("{}", orbit.mu_m3_s2)},
    }};
}

std::string orbit_formula(const Body& body) {
    return body.role == BodyRole::Planet ? "kepler_planet_host_mass_v1"
                                         : "kepler_binary_barycentric_v1";
}

std::string orbit_decision_hash(const Body& body) {
    if (!body.orbit) return {};
    const Orbit& o = *body.orbit;
    const std::string text = std::format(
        "body={}\nparent={}\nformula={}\na={}\ne={}\ni={}\nnode={}\n"
        "peri={}\nanomaly={}\nepoch={}\nmu={}\nperiod={}\n",
        body.stable_key, o.parent_key, orbit_formula(body),
        o.semi_major_axis_m, o.eccentricity, o.inclination_deg,
        o.longitude_ascending_node_deg, o.argument_periapsis_deg,
        o.mean_anomaly_at_epoch_deg, o.epoch_game_us, o.mu_m3_s2,
        o.period_seconds);
    return catalog::Sha256::hex_of(text);
}

bool insert_orbit(catalog::ICatalogConnection& connection,
                  const Body& body, std::int64_t body_id,
                  std::int64_t parent_id, std::string& error_out) {
    if (!body.orbit) return true;
    const Orbit& orbit = *body.orbit;
    std::int64_t orbit_id = 0;
    if (!execute(
            connection,
            "INSERT INTO orbits (body_id, parent_body_id, semi_major_axis_m, "
            "eccentricity, inclination_deg, lon_asc_node_deg, "
            "arg_periapsis_deg, mean_anomaly_at_epoch_deg, epoch_game_us, "
            "mu_m3_s2, mu_source, orbit_provenance) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'generated', 'generated')",
            {DbParam::make_integer(body_id), DbParam::make_integer(parent_id),
             DbParam::make_number(orbit.semi_major_axis_m),
             DbParam::make_number(orbit.eccentricity),
             DbParam::make_number(orbit.inclination_deg),
             DbParam::make_number(orbit.longitude_ascending_node_deg),
             DbParam::make_number(orbit.argument_periapsis_deg),
             DbParam::make_number(orbit.mean_anomaly_at_epoch_deg),
             DbParam::make_integer(orbit.epoch_game_us),
             DbParam::make_number(orbit.mu_m3_s2)},
            &orbit_id, error_out)) {
        return false;
    }

    const auto elements = orbit_elements(orbit);
    const std::string formula = orbit_formula(body);
    const std::string inputs = std::format(
        "{{\"parent_stable_key\":\"{}\",\"semi_major_axis_m\":{},"
        "\"eccentricity\":{},\"mu_m3_s2\":{},\"formula_id\":\"{}\"}}",
        orbit.parent_key, orbit.semi_major_axis_m, orbit.eccentricity,
        orbit.mu_m3_s2, formula);
    for (const ElementValue& element : elements) {
        const std::string provenance_text =
            std::format("element={}\nvalue={}\nformula={}\ninputs={}\n",
                        element.key, element.value, formula, inputs);
        const std::string hash = catalog::Sha256::hex_of(provenance_text);
        if (!execute(
                connection,
                "INSERT INTO synthetic_orbit_element_provenance "
                "(orbit_id, element_key, formula_id, reference_frame, "
                "assumption_note, inputs_json, canonical_hash) "
                "VALUES (?, ?, ?, ?, ?, ?, ?)",
                {DbParam::make_integer(orbit_id),
                 DbParam::make_text(std::string(element.key)),
                 DbParam::make_text(formula),
                 DbParam::make_text(body.role == BodyRole::Planet
                                        ? "system_plane"
                                        : "barycentric"),
                 DbParam::make_text(
                     "P2 deterministic two-body Keplerian approximation"),
                 DbParam::make_text(inputs), DbParam::make_text(hash)},
                nullptr, error_out)) {
            return false;
        }
    }
    return true;
}

bool insert_body(catalog::ICatalogConnection& connection,
                 std::int64_t system_id, std::int64_t generation_run_id,
                 const Body& body, std::int64_t existing_primary_id,
                 std::int64_t& body_id_out, std::string& error_out) {
    if (body.role == BodyRole::PrimaryStar) {
        body_id_out = existing_primary_id;
        return true;
    }
    const std::string type = role_type(body.role);
    const DbParam mass = finite_positive(body.mass_kg)
                             ? DbParam::make_number(body.mass_kg)
                             : DbParam::null();
    const DbParam radius = finite_positive(body.radius_m)
                               ? DbParam::make_number(body.radius_m)
                               : DbParam::null();
    const DbParam luminosity = finite_positive(body.luminosity_w)
                                   ? DbParam::make_number(body.luminosity_w)
                                   : DbParam::null();
    const DbParam temperature = finite_positive(body.temperature_k)
                                    ? DbParam::make_number(body.temperature_k)
                                    : DbParam::null();
    const std::string mass_quality =
        mass.kind == DbParam::Kind::Null ? "unknown" : "generated";
    const std::string radius_quality =
        radius.kind == DbParam::Kind::Null ? "unknown" : "generated";
    const std::string luminosity_quality =
        luminosity.kind == DbParam::Kind::Null ? "unknown" : "generated";
    const std::string temperature_quality =
        temperature.kind == DbParam::Kind::Null ? "unknown" : "generated";
    if (!execute(
            connection,
            "INSERT INTO celestial_bodies (system_id, type_key, "
            "local_designation, display_name, mass_kg, mass_quality, radius_m, "
            "radius_quality, luminosity_w, luminosity_quality, temperature_k, "
            "temperature_quality, spectral_class) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            {DbParam::make_integer(system_id), DbParam::make_text(type),
             DbParam::make_text(body.stable_key),
             DbParam::make_text(body.display_name), mass,
             DbParam::make_text(mass_quality), radius,
             DbParam::make_text(radius_quality), luminosity,
             DbParam::make_text(luminosity_quality), temperature,
             DbParam::make_text(temperature_quality),
             body.spectral_class.empty()
                 ? DbParam::null()
                 : DbParam::make_text(body.spectral_class)},
            &body_id_out, error_out)) {
        return false;
    }
    return execute(
        connection,
        "INSERT INTO body_provenance (body_id, origin, generation_run_id, "
        "body_seed, notes) VALUES (?, 'generated', ?, ?, ?)",
        {DbParam::make_integer(body_id_out),
         DbParam::make_integer(generation_run_id),
         DbParam::make_uint64(body.body_seed),
         DbParam::make_text("K1007-014B P2 " + body_model_label(body))},
        nullptr, error_out);
}

bool insert_metadata(catalog::ICatalogConnection& connection,
                     std::int64_t population_run_id,
                     std::int64_t system_population_id,
                     std::int64_t body_id, const SystemInput& input,
                     const Body& body, std::string& error_out) {
    const DbParam class_value =
        body.role == BodyRole::Planet
            ? DbParam::make_text(std::string(to_string(body.planet_class)))
            : DbParam::null();
    const DbParam luminosity =
        finite_positive(body.luminosity_w)
            ? DbParam::make_number(body.luminosity_w)
            : DbParam::null();
    const DbParam temperature =
        finite_positive(body.temperature_k)
            ? DbParam::make_number(body.temperature_k)
            : DbParam::null();
    const DbParam density =
        finite_positive(body.assumed_density_kg_m3)
            ? DbParam::make_number(body.assumed_density_kg_m3)
            : DbParam::null();
    const DbParam equilibrium =
        body.equilibrium_temperature_k
            ? DbParam::make_number(*body.equilibrium_temperature_k)
            : DbParam::null();
    return execute(
        connection,
        "INSERT INTO synthetic_body_metadata "
        "(body_id, population_run_id, system_population_id, stable_body_key, "
        "body_seed, body_role, confidence_tier, planet_class, model_label, "
        "luminosity_proxy_w, spectral_class_proxy, temperature_proxy_k, "
        "assumed_density_kg_m3, equilibrium_temperature_proxy_k, "
        "source_input_hash, canonical_hash) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
        {DbParam::make_integer(body_id),
         DbParam::make_integer(population_run_id),
         DbParam::make_integer(system_population_id),
         DbParam::make_text(body.stable_key),
         DbParam::make_uint64(body.body_seed),
         DbParam::make_text(std::string(to_string(body.role))),
         DbParam::make_text(body.confidence_tier), class_value,
         DbParam::make_text(body_model_label(body)), luminosity,
         body.spectral_class.empty() ? DbParam::null()
                                     : DbParam::make_text(body.spectral_class),
         temperature, density, equilibrium,
         DbParam::make_text(input.v1_canonical_hash),
         DbParam::make_text(body_hash(body))},
        nullptr, error_out);
}

bool insert_orbit_decision(catalog::ICatalogConnection& connection,
                           std::int64_t population_run_id,
                           std::int64_t system_population_id,
                           std::int64_t body_id, const Body& body,
                           std::string& error_out) {
    if (!body.orbit) return true;
    const std::string hash = orbit_decision_hash(body);
    return execute(
        connection,
        "INSERT INTO synthetic_orbit_decisions "
        "(population_run_id, system_population_id, body_id, stable_body_key, "
        "parent_stable_key, decision, reason_code, canonical_hash) "
        "VALUES (?, ?, ?, ?, ?, 'active', NULL, ?)",
        {DbParam::make_integer(population_run_id),
         DbParam::make_integer(system_population_id),
         DbParam::make_integer(body_id),
         DbParam::make_text(body.stable_key),
         DbParam::make_text(body.orbit->parent_key),
         DbParam::make_text(hash)},
        nullptr, error_out);
}

bool insert_population_outcome_decision(
    catalog::ICatalogConnection& connection, std::int64_t population_run_id,
    std::int64_t system_population_id, const SystemPopulation& population,
    std::string& error_out) {
    const bool any_planet = std::any_of(
        population.bodies.begin(), population.bodies.end(),
        [](const Body& body) { return body.role == BodyRole::Planet; });
    if (any_planet) return true;
    const std::string key = population.stable_key + "-PLANET-POPULATION";
    const std::string hash = catalog::Sha256::hex_of(
        std::format("system={}\noutcome={}\nrequested={}\n",
                    population.stable_key, population.outcome_code,
                    population.requested_planet_count));
    return execute(
        connection,
        "INSERT INTO synthetic_orbit_decisions "
        "(population_run_id, system_population_id, body_id, stable_body_key, "
        "parent_stable_key, decision, reason_code, canonical_hash) "
        "VALUES (?, ?, NULL, ?, NULL, 'deferred', ?, ?)",
        {DbParam::make_integer(population_run_id),
         DbParam::make_integer(system_population_id),
         DbParam::make_text(key),
         DbParam::make_text(population.outcome_code),
         DbParam::make_text(hash)},
        nullptr, error_out);
}

bool persist_system(catalog::ICatalogConnection& connection,
                    std::int64_t population_run_id,
                    std::int64_t expansion_id,
                    std::int64_t generation_run_id,
                    const Work& work, const SystemPopulation& population,
                    std::size_t& body_count, std::size_t& orbit_count,
                    std::string& error_out) {
    const SystemInput& input = work.input;
    std::size_t planet_count = 0;
    std::size_t star_count = 0;
    for (const Body& body : population.bodies) {
        if (body.role == BodyRole::Planet) ++planet_count;
        if (body.role == BodyRole::PrimaryStar ||
            body.role == BodyRole::SecondaryStar)
            ++star_count;
    }
    std::int64_t system_population_id = 0;
    if (!execute(
            connection,
            "INSERT INTO synthetic_system_populations "
            "(population_run_id, expansion_id, system_id, system_ordinal, "
            "stable_key, system_seed, v1_canonical_hash, architecture, "
            "requested_planet_count, planet_count, star_count, outcome_code, "
            "canonical_hash) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            {DbParam::make_integer(population_run_id),
             DbParam::make_integer(expansion_id),
             DbParam::make_integer(work.system_id),
             DbParam::make_uint64(input.ordinal),
             DbParam::make_text(input.stable_key),
             DbParam::make_uint64(population.system_seed),
             DbParam::make_text(input.v1_canonical_hash),
             DbParam::make_text(std::string(to_string(population.architecture))),
             DbParam::make_uint64(population.requested_planet_count),
             DbParam::make_uint64(planet_count), DbParam::make_uint64(star_count),
             DbParam::make_text(population.outcome_code),
             DbParam::make_text(population.canonical_hash)},
            &system_population_id, error_out)) {
        return false;
    }

    std::map<std::string, std::int64_t> body_ids;
    for (const Body& body : population.bodies) {
        std::int64_t body_id = 0;
        if (body.role == BodyRole::PrimaryStar) {
            body_id = work.primary_body_id;
        } else {
            if (!count_is_zero(
                    connection,
                    "SELECT COUNT(*) FROM celestial_bodies WHERE system_id = ? "
                    "AND local_designation = ?",
                    {DbParam::make_integer(work.system_id),
                     DbParam::make_text(body.stable_key)},
                    error_out) ||
                !insert_body(connection, work.system_id, generation_run_id, body,
                             work.primary_body_id, body_id, error_out)) {
                return false;
            }
            ++body_count;
        }
        if (body_id <= 0 ||
            !body_ids.emplace(body.stable_key, body_id).second) {
            error_out = "duplicate or invalid stable body key in generated population";
            return false;
        }
        if (!insert_metadata(connection, population_run_id,
                             system_population_id, body_id, input, body,
                             error_out)) {
            return false;
        }
        for (const std::string& warning : body.warnings) {
            if (!insert_warning(connection, population_run_id,
                                system_population_id, body.stable_key, warning,
                                body_model_label(body), error_out)) {
                return false;
            }
        }
    }

    for (const Body& body : population.bodies) {
        if (!body.orbit) continue;
        const auto body_id = body_ids.find(body.stable_key);
        const auto parent_id = body_ids.find(body.orbit->parent_key);
        if (body_id == body_ids.end() || parent_id == body_ids.end()) {
            error_out = "generated orbit references a missing stable body key";
            return false;
        }
        if (!count_is_zero(connection,
                           "SELECT COUNT(*) FROM orbits WHERE body_id = ?",
                           {DbParam::make_integer(body_id->second)}, error_out) ||
            !insert_orbit(connection, body, body_id->second, parent_id->second,
                          error_out) ||
            !insert_orbit_decision(connection, population_run_id,
                                   system_population_id, body_id->second, body,
                                   error_out)) {
            return false;
        }
        ++orbit_count;
    }
    if (!insert_population_outcome_decision(
            connection, population_run_id, system_population_id, population,
            error_out)) {
        return false;
    }
    for (const std::string& reason : population.reason_codes) {
        if (!insert_warning(connection, population_run_id,
                            system_population_id, std::nullopt, reason,
                            population.outcome_code, error_out)) {
            return false;
        }
    }
    for (const std::string& warning : population.warnings) {
        if (!insert_warning(connection, population_run_id,
                            system_population_id, std::nullopt, warning, {},
                            error_out)) {
            return false;
        }
    }
    return true;
}

} // namespace

} // namespace kepler::universe_generation::population
