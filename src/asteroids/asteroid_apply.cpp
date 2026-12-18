#include "asteroids/asteroid_apply.hpp"

#include "catalog/sha256.hpp"
#include "generation/canonical.hpp"
#include "universe_generation/population.hpp"
#include "universe_generation/population_apply.hpp"
#include "universe_generation/moon_apply.hpp"
#include "universe_generation/universe_generation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace kepler::asteroids {
namespace {

using catalog::DbParam;
using catalog::DbValue;

struct Expansion final {
    std::int64_t expansion_id{0};
    std::int64_t generation_run_id{0};
    std::uint64_t completed_through{101};
    std::uint64_t requested_target{101};
    std::uint64_t seed{0};
    std::string policy_version;
    std::string config_identity;
    std::string generation_key;
    std::string generation_version;
};

struct StageSource final {
    std::optional<Expansion> expansion;
    std::int64_t population_run_id{0};
    std::int64_t moon_run_id{0};
    std::string population_policy;
    std::string population_version;
    std::uint64_t population_seed{0};
    std::string population_config_identity;
    universe_generation::Config v1_config;
    universe_generation::population::Config population_config;
    std::string moon_policy;
    std::string moon_version;
    std::uint64_t moon_seed{0};
    std::string moon_config_identity;
    std::string identity;
};

struct DbSystem final {
    std::int64_t system_id{0};
    std::uint64_t ordinal{0};
    std::string source_designation;
    std::string stable_key;
    std::string architecture;
    std::string v1_hash;
    std::string population_hash;
    double v1_primary_mass_kg{0};
    double v1_primary_radius_m{0};
    double v1_primary_temperature_k{0};
    std::optional<double> observed_star_count_min;
    std::optional<double> observed_star_count_max;
    SystemInput input;
    std::map<std::string, std::int64_t> host_body_ids;
    SystemResult generated;
};

struct DbBody final {
    std::int64_t system_id{0};
    std::int64_t body_id{0};
    std::string stable_key;
    std::string type_key;
    std::string role;
    double mass_kg{0};
    double radius_m{0};
    double temperature_k{0};
    std::string parent_key;
    std::string parent_type;
    std::optional<Orbit> orbit;
};

struct Context final {
    StageSource source;
    Constants constants;
    universe_generation::population::GenerationConstants population_constants;
    std::string config_identity;
    std::uint64_t target{101};
    std::uint64_t completed_through{0};
    std::uint64_t first{1};
    std::uint64_t last{0};
    std::int64_t generation_run_id{0};
    std::int64_t asteroid_run_id{0};
    std::vector<DbSystem> systems;
};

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
               const std::vector<DbParam>& params, std::vector<DbValue>& row,
               std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, sql, params, rows, error_out)) return false;
    if (rows.size() != 1) {
        error_out = "asteroid preflight expected exactly one database row";
        return false;
    }
    row = std::move(rows.front());
    return true;
}

std::string hash_text(std::string_view text_value) {
    return catalog::Sha256::hex_of(std::string(text_value));
}

std::string observed_system_key(std::string_view designation) {
    return "OBS-" +
           hash_text("k1007-observed-system-key-v1\n" +
                     std::string(designation) + "\n");
}

bool is_sha256(std::string_view value) {
    return value.size() == 64 &&
           std::all_of(value.begin(), value.end(), [](unsigned char ch) {
               return (ch >= '0' && ch <= '9') ||
                      (ch >= 'a' && ch <= 'f');
           });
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

bool verify_database(catalog::ICatalogConnection& connection,
                     std::string& error_out) {
    std::vector<DbValue> row;
    if (!query_one(connection, "SELECT DATABASE()", {}, row, error_out) ||
        row.size() != 1 || !text(row[0]) || *text(row[0]) != "kepler1007") {
        if (error_out.empty())
            error_out = "asteroid completion requires local database kepler1007";
        return false;
    }
    return verify_migration_history(connection, error_out);
}

bool verify_observed_baseline(catalog::ICatalogConnection& connection,
                              std::string& error_out) {
    static constexpr std::array<std::pair<std::string_view, std::int64_t>, 6>
        kChecks{{
            {"SELECT COUNT(*) FROM systems s WHERE NOT EXISTS "
             "(SELECT 1 FROM universe_system_generation u "
             "WHERE u.system_id = s.system_id)",
             101},
            {"SELECT COUNT(*) FROM celestial_bodies b JOIN body_provenance p "
             "ON p.body_id = b.body_id WHERE b.type_key = 'planet' "
             "AND p.origin = 'catalog'",
             215},
            {"SELECT COUNT(*) FROM orbits o JOIN celestial_bodies b "
             "ON b.body_id = o.body_id JOIN body_provenance p "
             "ON p.body_id = b.body_id WHERE b.type_key = 'planet' "
             "AND p.origin = 'catalog'",
             211},
            {"SELECT COUNT(*) FROM orbit_solutions "
             "WHERE lifecycle_status = 'draft'",
             2},
            {"SELECT COUNT(*) FROM catalog_observations", 7679},
            {"SELECT COUNT(*) FROM moon_population_entries e "
             "JOIN celestial_bodies b ON b.body_id = e.body_id "
             "JOIN generation_runs g ON g.run_id = e.generation_run_id "
             "WHERE b.type_key = 'moon' AND g.generator_key = 'moon-populate'",
             617},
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

bool load_constants(catalog::ICatalogConnection& connection,
                    Constants& constants_out,
                    universe_generation::population::GenerationConstants&
                        population_constants_out,
                    universe_generation::population::Config& population_config,
                    std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT constant_key, value FROM game_constants "
               "WHERE constant_key IN ('gravitational_constant', "
               "'astronomical_unit_m', 'solar_mass_kg', 'solar_radius_m', "
               "'earth_mass_kg', 'solar_luminosity_w', "
               "'stefan_boltzmann_w_m2_k4', "
               "'solar_effective_temperature_k') "
               "ORDER BY constant_key",
               {}, rows, error_out)) {
        return false;
    }
    std::map<std::string, double> values;
    for (const auto& row : rows) {
        if (row.size() != 2 || !text(row[0]) || !number(row[1])) {
            error_out = "invalid physical constant row for asteroid generation";
            return false;
        }
        values.emplace(*text(row[0]), *number(row[1]));
    }
    if (values.size() != 8 || !values.contains("gravitational_constant") ||
        !values.contains("astronomical_unit_m") ||
        !values.contains("solar_mass_kg") ||
        !values.contains("solar_radius_m") ||
        !values.contains("earth_mass_kg") ||
        !values.contains("solar_luminosity_w") ||
        !values.contains("stefan_boltzmann_w_m2_k4") ||
        !values.contains("solar_effective_temperature_k")) {
        error_out = "required asteroid physical constants are missing";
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
    constants_out = {values.at("gravitational_constant"),
                     values.at("astronomical_unit_m"),
                     values.at("solar_mass_kg")};
    population_constants_out = {
        values.at("gravitational_constant"),
        values.at("solar_mass_kg"),
        values.at("solar_radius_m"),
        values.at("earth_mass_kg"),
        values.at("astronomical_unit_m"),
        values.at("solar_luminosity_w")};
    population_config.stefan_boltzmann_w_m2_k4 =
        values.at("stefan_boltzmann_w_m2_k4");
    population_config.solar_effective_temperature_k =
        values.at("solar_effective_temperature_k");
    return constants_out.validate(error_out) &&
           population_constants_out.validate(error_out);
}

bool verify_generation_run(catalog::ICatalogConnection& connection,
                          std::int64_t run_id, std::string_view generator_key,
                          std::string_view generator_version,
                          std::uint64_t seed,
                          std::string_view expected_parameters,
                          std::string& error_out) {
    std::vector<DbValue> row;
    return query_one(
               connection,
               "SELECT generator_key, generator_version, seed, parameters "
               "FROM generation_runs WHERE run_id = ?",
               {DbParam::make_integer(run_id)}, row, error_out) &&
           row.size() == 4 && text(row[0]) && text(row[1]) &&
           integer(row[2]) && text(row[3]) &&
           *text(row[0]) == generator_key &&
           *text(row[1]) == generator_version &&
           static_cast<std::uint64_t>(*integer(row[2])) == seed &&
           *text(row[3]) == expected_parameters;
}

bool load_stage_source(catalog::ICatalogConnection& connection,
                       std::uint64_t requested_target, StageSource& source_out,
                       std::uint64_t& target_out,
                       const universe_generation::population::
                           GenerationConstants& population_constants,
                       std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT expansion_id, generation_run_id, generator_key, generator_version, "
               "policy_version, seed, config_identity, completed_through, "
               "requested_target, baseline_count FROM universe_expansions "
               "ORDER BY expansion_id",
               {}, rows, error_out)) {
        return false;
    }
    if (rows.size() > 1) {
        error_out = "multiple V010 expansion ledgers are not safely adoptable";
        return false;
    }
    if (!rows.empty()) {
        const auto& row = rows.front();
        if (row.size() != 10 || !integer(row[0]) || !integer(row[1]) ||
            !text(row[2]) || !text(row[3]) || !text(row[4]) ||
            !integer(row[5]) || !text(row[6]) || !integer(row[7]) ||
            !integer(row[8]) || !integer(row[9])) {
            error_out = "malformed V010 expansion identity";
            return false;
        }
        Expansion expansion;
        expansion.expansion_id = *integer(row[0]);
        expansion.generation_run_id = *integer(row[1]);
        expansion.generation_key = *text(row[2]);
        expansion.generation_version = *text(row[3]);
        expansion.policy_version = *text(row[4]);
        expansion.seed = static_cast<std::uint64_t>(*integer(row[5]));
        expansion.config_identity = *text(row[6]);
        expansion.completed_through =
            static_cast<std::uint64_t>(*integer(row[7]));
        expansion.requested_target =
            static_cast<std::uint64_t>(*integer(row[8]));
        const auto baseline_count =
            static_cast<std::uint64_t>(*integer(row[9]));
        if (expansion.generation_key != "universe-expand" ||
            expansion.generation_version != "1.0.0" ||
            expansion.completed_through < 101 ||
            expansion.completed_through > 1'000'000 ||
            baseline_count != 101 ||
            expansion.config_identity.size() != 64) {
            error_out = "V010 expansion identity/checkpoint is invalid";
            return false;
        }
        source_out.v1_config.seed = expansion.seed;
        source_out.v1_config.policy_version = expansion.policy_version;
        if (source_out.v1_config.identity() != expansion.config_identity) {
            error_out = "V010 expansion config identity does not recompute";
            return false;
        }
        source_out.expansion = expansion;
        target_out = requested_target == 0 ? expansion.requested_target
                                           : requested_target;
        if (target_out > expansion.completed_through) {
            error_out = "asteroid target exceeds completed V010 expansion";
            return false;
        }
    } else {
        target_out = requested_target == 0 ? 101 : requested_target;
        if (target_out != 101) {
            error_out = "synthetic asteroid target requires a completed V010 expansion";
            return false;
        }
    }
    if (target_out < 101 || target_out > 1'000'000) {
        error_out = "asteroid target must be within [101, 1000000]";
        return false;
    }

    std::string source_material =
        "k1007-asteroid-source-v1\nobserved_snapshot="
        "6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3\n";
    if (source_out.expansion) {
        const auto& expansion = *source_out.expansion;
        std::vector<DbValue> database_count;
        if (!query_one(connection, "SELECT COUNT(*) FROM systems", {},
                       database_count, error_out) ||
            database_count.size() != 1 || !integer(database_count[0]) ||
            static_cast<std::uint64_t>(*integer(database_count[0])) !=
                expansion.completed_through) {
            if (error_out.empty())
                error_out = "system rows do not match the completed V010 expansion";
            return false;
        }
        std::vector<DbValue> population;
        if (!query_one(
                connection,
                "SELECT population_run_id, generation_run_id, generator_key, generator_version, "
                "policy_version, seed, config_identity, completed_through "
                "FROM synthetic_population_runs WHERE expansion_id = ?",
                {DbParam::make_integer(expansion.expansion_id)}, population,
                error_out) ||
            population.size() != 8 || !integer(population[0]) ||
            !integer(population[1]) || !text(population[2]) ||
            !text(population[3]) || !text(population[4]) ||
            !integer(population[5]) || !text(population[6]) ||
            !integer(population[7])) {
            if (error_out.empty())
                error_out = "V011 synthetic population run is missing or malformed";
            return false;
        }
        source_out.population_run_id = *integer(population[0]);
        source_out.population_policy = *text(population[4]);
        source_out.population_version = *text(population[3]);
        source_out.population_seed =
            static_cast<std::uint64_t>(*integer(population[5]));
        source_out.population_config_identity = *text(population[6]);
        source_out.population_config.seed = source_out.population_seed;
        source_out.population_config.policy_version =
            source_out.population_policy;
        if (*text(population[2]) != "synthetic-populate" ||
            source_out.population_version != "1.0.0" ||
            static_cast<std::uint64_t>(*integer(population[7])) !=
                expansion.completed_through) {
            error_out = "V011 population checkpoint/identity does not cover V010";
            return false;
        }
        std::string config_error;
        if (!source_out.population_config.validate(config_error) ||
            source_out.population_config.identity(population_constants) !=
                source_out.population_config_identity) {
            error_out = "V011 population policy/constants identity mismatch";
            return false;
        }
        const auto population_run_id = *integer(population[1]);
        const std::string population_parameters = std::format(
            "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\","
            "\"seed\":{}}}",
            source_out.population_config_identity,
            source_out.population_policy, source_out.population_seed);
        if (!verify_generation_run(
                connection, population_run_id, "synthetic-populate", "1.0.0",
                source_out.population_seed, population_parameters, error_out)) {
            if (error_out.empty())
                error_out = "V011 population generation identity mismatch";
            return false;
        }
        std::vector<DbValue> population_count;
        if (!query_one(
                connection,
                "SELECT COUNT(*) FROM synthetic_system_populations "
                "WHERE population_run_id = ?",
                {DbParam::make_integer(source_out.population_run_id)},
                population_count, error_out) ||
            population_count.size() != 1 || !integer(population_count[0]) ||
            static_cast<std::uint64_t>(*integer(population_count[0])) !=
                expansion.completed_through - 101) {
            if (error_out.empty())
                error_out = "V011 population rows do not cover the V010 expansion";
            return false;
        }

        std::vector<DbValue> moons;
        if (!query_one(
                connection,
                "SELECT moon_population_run_id, generation_run_id, generator_key, "
                "generator_version, policy_version, seed, config_identity, "
                "completed_through FROM synthetic_moon_population_runs "
                "WHERE population_run_id = ?",
                {DbParam::make_integer(source_out.population_run_id)}, moons,
                error_out) ||
            moons.size() != 8 || !integer(moons[0]) || !integer(moons[1]) ||
            !text(moons[2]) || !text(moons[3]) || !text(moons[4]) ||
            !integer(moons[5]) || !text(moons[6]) || !integer(moons[7])) {
            if (error_out.empty())
                error_out = "V011 generated-moon run is missing or malformed";
            return false;
        }
        source_out.moon_run_id = *integer(moons[0]);
        source_out.moon_policy = *text(moons[4]);
        source_out.moon_version = *text(moons[3]);
        source_out.moon_seed = static_cast<std::uint64_t>(*integer(moons[5]));
        source_out.moon_config_identity = *text(moons[6]);
        if (*text(moons[2]) != "synthetic-moon-populate" ||
            source_out.moon_version != "1.0.0" ||
            static_cast<std::uint64_t>(*integer(moons[7])) !=
                expansion.completed_through) {
            error_out = "V011 moon checkpoint/identity does not cover V010";
            return false;
        }
        const std::string moon_parameters = std::format(
            "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\","
            "\"population_config_identity\":\"{}\",\"seed\":{}}}",
            source_out.moon_config_identity, source_out.moon_policy,
            source_out.population_config_identity, source_out.moon_seed);
        if (!verify_generation_run(
                connection, *integer(moons[1]), "synthetic-moon-populate",
                source_out.moon_version, source_out.moon_seed,
                moon_parameters, error_out)) {
            if (error_out.empty())
                error_out = "V011 moon generation identity mismatch";
            return false;
        }
        std::vector<DbValue> moon_count;
        if (!query_one(
                connection,
                "SELECT COUNT(*) FROM synthetic_moon_system_populations "
                "WHERE moon_population_run_id = ?",
                {DbParam::make_integer(source_out.moon_run_id)}, moon_count,
                error_out) ||
            moon_count.size() != 1 || !integer(moon_count[0]) ||
            static_cast<std::uint64_t>(*integer(moon_count[0])) !=
                expansion.completed_through - 101) {
            if (error_out.empty())
                error_out = "V011 moon rows do not cover the V010 expansion";
            return false;
        }
        const std::string expansion_parameters = std::format(
            "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\","
            "\"baseline_count\":101}}",
            expansion.config_identity, expansion.policy_version);
        if (!verify_generation_run(
                connection, expansion.generation_run_id,
                expansion.generation_key, expansion.generation_version,
                expansion.seed, expansion_parameters, error_out)) {
            if (error_out.empty())
                error_out = "V010 generation run identity mismatch";
            return false;
        }
        source_material += std::format(
            "v010={}|{}|{}|{}|{}\nv011_population={}|{}|{}|{}\n"
            "v011_moons={}|{}|{}|{}\n",
            expansion.generation_key, expansion.generation_version,
            expansion.policy_version, expansion.seed,
            expansion.config_identity, source_out.population_policy,
            source_out.population_version, source_out.population_seed,
            source_out.population_config_identity, source_out.moon_policy,
            source_out.moon_version, source_out.moon_seed,
            source_out.moon_config_identity);
        universe_generation::population::ApplyRequest population_request;
        population_request.policy = source_out.population_config;
        population_request.target_system_count = expansion.completed_through;
        population_request.batch_size = 4096;
        const auto population_verification =
            universe_generation::population::apply_population(
                connection, population_request);
        if (!population_verification.error.empty() ||
            !population_verification.idempotent ||
            population_verification.completed_through !=
                expansion.completed_through) {
            error_out =
                "V011 population prefix failed canonical re-verification: " +
                population_verification.error;
            return false;
        }

        universe_generation::population::MoonApplyRequest moon_request;
        moon_request.policy.seed = source_out.moon_seed;
        moon_request.policy.policy_version = source_out.moon_policy;
        moon_request.target_system_count = expansion.completed_through;
        moon_request.batch_size = 4096;
        const auto moon_verification =
            universe_generation::population::apply_generated_moons(
                connection, moon_request);
        if (!moon_verification.error.empty() || !moon_verification.idempotent ||
            moon_verification.completed_through !=
                expansion.completed_through) {
            error_out =
                "V011 generated-moon prefix failed canonical re-verification: " +
                moon_verification.error;
            return false;
        }
    } else {
        std::vector<DbValue> database_count;
        if (!query_one(connection, "SELECT COUNT(*) FROM systems", {},
                       database_count, error_out) ||
            database_count.size() != 1 || !integer(database_count[0]) ||
            *integer(database_count[0]) != 101) {
            if (error_out.empty())
                error_out = "non-observed system rows exist without a V010 expansion";
            return false;
        }
        source_material += "v010=none\nv011_population=none\nv011_moons=none\n";
    }
    source_out.identity = hash_text(source_material);
    return true;
}

bool load_observed_systems(catalog::ICatalogConnection& connection,
                           std::uint64_t first, std::uint64_t last,
                           std::vector<DbSystem>& systems,
                           std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(
            connection,
            "SELECT system_id, system_ordinal, internal_designation, "
            "star_count_min, star_count_max FROM ("
            " SELECT system_id, internal_designation, star_count_min, "
            " star_count_max, ROW_NUMBER() OVER "
            " (ORDER BY internal_designation) AS system_ordinal FROM ("
            "  SELECT s.system_id, s.internal_designation, "
            "  MIN(o.value_double) AS star_count_min, "
            "  MAX(o.value_double) AS star_count_max FROM systems s "
            "  LEFT JOIN universe_system_generation u "
            "  ON u.system_id = s.system_id "
            "  LEFT JOIN catalog_observations o "
            "  ON o.subject_system_id = s.system_id "
            "  AND o.property_key = 'sy_snum' "
            "  AND o.value_status = 'reported' "
            "  WHERE u.system_id IS NULL "
            "  GROUP BY s.system_id, s.internal_designation"
            " ) AS observed_base"
            ") AS observed_ranked WHERE system_ordinal BETWEEN ? AND ? "
            "ORDER BY system_ordinal",
            {DbParam::make_uint64(first), DbParam::make_uint64(last)}, rows,
            error_out)) {
        return false;
    }
    for (const auto& row : rows) {
        if (row.size() != 5 || !integer(row[0]) || !integer(row[1]) ||
            !text(row[2])) {
            error_out = "malformed observed system identity row";
            return false;
        }
        DbSystem system;
        system.system_id = *integer(row[0]);
        system.ordinal = static_cast<std::uint64_t>(*integer(row[1]));
        system.source_designation = *text(row[2]);
        system.stable_key = observed_system_key(system.source_designation);
        if (const auto min_value = number(row[3])) {
            system.observed_star_count_min = *min_value;
        }
        if (const auto max_value = number(row[4])) {
            system.observed_star_count_max = *max_value;
        }
        system.input.stable_key = system.stable_key;
        system.input.source_identity =
            "NASA-PSCOMPPARS|"
            "6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3|"
            "designation=" +
            system.source_designation;
        systems.push_back(std::move(system));
    }
    return true;
}

bool load_synthetic_systems(catalog::ICatalogConnection& connection,
                            const Expansion& expansion,
                            std::uint64_t first, std::uint64_t last,
                            std::vector<DbSystem>& systems,
                            std::string& error_out) {
    if (first > last) return true;
    std::vector<std::vector<DbValue>> rows;
    if (!query(
            connection,
            "SELECT s.system_id, u.system_ordinal, u.stable_key, "
            "u.canonical_hash, p.architecture, p.v1_canonical_hash, "
            "p.canonical_hash FROM universe_system_generation u "
            "JOIN systems s ON s.system_id = u.system_id "
            "LEFT JOIN synthetic_system_populations p "
            "ON p.system_id = u.system_id "
            "WHERE u.expansion_id = ? AND u.system_ordinal BETWEEN ? AND ? "
            "ORDER BY u.system_ordinal",
            {DbParam::make_integer(expansion.expansion_id),
             DbParam::make_uint64(first), DbParam::make_uint64(last)},
            rows, error_out)) {
        return false;
    }
    if (rows.size() != last - first + 1) {
        error_out = "V010/V011 synthetic population checkpoint has a gap";
        return false;
    }
    for (const auto& row : rows) {
        if (row.size() != 7 || !integer(row[0]) || !integer(row[1]) ||
            !text(row[2]) || !text(row[3]) || !text(row[4]) ||
            !text(row[5]) || !text(row[6])) {
            error_out = "synthetic system lacks complete V010/V011 identity";
            return false;
        }
        DbSystem system;
        system.system_id = *integer(row[0]);
        system.ordinal = static_cast<std::uint64_t>(*integer(row[1]));
        system.stable_key = *text(row[2]);
        system.architecture = *text(row[4]);
        system.v1_hash = *text(row[5]);
        system.population_hash = *text(row[6]);
        system.input.stable_key = system.stable_key;
        system.input.source_identity =
            "V010|" + system.v1_hash + "|V011|" + system.population_hash;
        const auto generated_v1 =
            universe_generation::generate_system(system.ordinal,
                                                 universe_generation::Config{
                                                     .seed = expansion.seed,
                                                     .policy_version =
                                                         expansion.policy_version});
        if (generated_v1.stable_key != system.stable_key ||
            generated_v1.canonical_hash != system.v1_hash) {
            error_out = "V010 stable identity/content mismatch at ordinal " +
                        std::to_string(system.ordinal);
            return false;
        }
        system.v1_primary_mass_kg = generated_v1.star_mass_kg;
        system.v1_primary_radius_m = generated_v1.star_radius_m;
        system.v1_primary_temperature_k = generated_v1.star_temperature_k;
        systems.push_back(std::move(system));
    }
    return true;
}

bool load_bodies(catalog::ICatalogConnection& connection,
                 std::vector<DbSystem>& systems, double outer_limit_m,
                 const StageSource& source,
                 const universe_generation::population::
                     GenerationConstants& population_constants,
                 std::string& error_out) {
    if (systems.empty()) return true;
    std::string sql =
        "SELECT b.system_id, b.body_id, b.local_designation, b.type_key, "
        "b.mass_kg, b.radius_m, b.temperature_k, m.body_role, o.parent_body_id, "
        "parent.local_designation, parent.type_key, o.semi_major_axis_m, "
        "o.eccentricity, o.inclination_deg, o.lon_asc_node_deg, "
        "o.arg_periapsis_deg, o.mean_anomaly_at_epoch_deg, o.epoch_game_us, "
        "o.mu_m3_s2 FROM celestial_bodies b "
        "LEFT JOIN synthetic_body_metadata m ON m.body_id = b.body_id "
        "LEFT JOIN orbits o ON o.body_id = b.body_id "
        "LEFT JOIN celestial_bodies parent "
        "ON parent.body_id = o.parent_body_id WHERE b.system_id IN (";
    std::vector<DbParam> params;
    for (std::size_t i = 0; i < systems.size(); ++i) {
        if (i != 0) sql += ',';
        sql += '?';
        params.push_back(DbParam::make_integer(systems[i].system_id));
    }
    sql += ") AND b.type_key IN ('star','barycenter','planet') "
           "ORDER BY b.system_id, b.local_designation";

    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, sql, params, rows, error_out)) return false;
    std::map<std::int64_t, std::vector<DbBody>> bodies_by_system;
    std::map<std::int64_t, DbSystem*> system_by_id;
    for (auto& system : systems) system_by_id.emplace(system.system_id, &system);

    for (const auto& row : rows) {
        if (row.size() != 19 || !integer(row[0]) || !integer(row[1]) ||
            !text(row[3])) {
            error_out = "malformed celestial-body input for asteroid stage";
            return false;
        }
        const auto system_it = system_by_id.find(*integer(row[0]));
        if (system_it == system_by_id.end()) {
            error_out = "asteroid body query returned a system outside the batch";
            return false;
        }
        DbSystem& system = *system_it->second;
        DbBody body;
        body.system_id = *integer(row[0]);
        body.body_id = *integer(row[1]);
        body.type_key = *text(row[3]);
        if (const auto designation = text(row[2]); designation) {
            body.stable_key = *designation;
        } else if (body.type_key == "star") {
            body.stable_key = system.stable_key + "|OBSERVED-STAR";
        } else if (body.type_key == "barycenter") {
            body.stable_key = system.stable_key + "|BARYCENTER";
        } else {
            system.input.forced_reason_code = "invalid_orbit_input";
            body.stable_key = system.stable_key + "|PLANET-UNNAMED";
        }
        if (const auto value = number(row[4]); value) body.mass_kg = *value;
        if (const auto value = number(row[5]); value) body.radius_m = *value;
        if (const auto value = number(row[6]); value) body.temperature_k = *value;
        if (const auto value = text(row[7]); value) body.role = *value;
        if (const auto value = text(row[9]); value) {
            body.parent_key = *value;
        } else if (const auto parent_type = text(row[10]); parent_type) {
            if (*parent_type == "barycenter")
                body.parent_key = system.stable_key + "|BARYCENTER";
            else if (*parent_type == "star")
                body.parent_key = system.stable_key + "|OBSERVED-STAR";
        }
        if (const auto value = text(row[10]); value) body.parent_type = *value;
        if (integer(row[8]) && number(row[11]) && number(row[12]) &&
            number(row[13]) && number(row[14]) && number(row[15]) &&
            number(row[16]) && integer(row[17]) && number(row[18])) {
            Orbit orbit;
            orbit.semi_major_axis_m = *number(row[11]);
            orbit.eccentricity = *number(row[12]);
            orbit.inclination_deg = *number(row[13]);
            orbit.longitude_ascending_node_deg = *number(row[14]);
            orbit.argument_periapsis_deg = *number(row[15]);
            orbit.mean_anomaly_at_epoch_deg = *number(row[16]);
            orbit.epoch_game_us = *integer(row[17]);
            orbit.mu_m3_s2 = *number(row[18]);
            orbit.period_seconds = 0.0; // not needed for clearance inputs
            body.orbit = orbit;
        }
        bodies_by_system[body.system_id].push_back(std::move(body));
    }

    for (auto& system : systems) {
        auto& bodies = bodies_by_system[system.system_id];
        std::vector<const DbBody*> stars;
        const DbBody* barycenter = nullptr;
        for (const auto& body : bodies) {
            if (body.type_key == "star") stars.push_back(&body);
            if (body.type_key == "barycenter" &&
                (!barycenter || body.role == "barycenter")) {
                barycenter = &body;
            }
        }

        if (system.ordinal > 101) {
            const auto primary = std::find_if(
                stars.begin(), stars.end(), [](const DbBody* body) {
                    return body->role == "primary_star";
                });
            if (primary == stars.end()) {
                error_out = "V011 population is missing its primary star at " +
                            system.stable_key;
                return false;
            }
            const DbBody& primary_body = **primary;
            if (primary_body.mass_kg != system.v1_primary_mass_kg ||
                primary_body.radius_m != system.v1_primary_radius_m ||
                primary_body.temperature_k != system.v1_primary_temperature_k) {
                error_out = "V011 primary-star content conflicts with V010 at " +
                            system.stable_key;
                return false;
            }
            universe_generation::population::SystemInput population_input{
                system.ordinal,
                system.stable_key,
                system.v1_hash,
                primary_body.mass_kg,
                primary_body.radius_m,
                primary_body.temperature_k};
            universe_generation::population::SystemPopulation expected;
            std::string generation_error;
            if (!universe_generation::population::generate_system_population(
                    population_input, source.population_config,
                    population_constants, expected, generation_error) ||
                expected.canonical_hash != system.population_hash ||
                universe_generation::population::to_string(
                    expected.architecture) != system.architecture) {
                error_out = "V011 canonical population mismatch at " +
                            system.stable_key;
                return false;
            }
        }

        if (system.ordinal <= 101) {
            if (!system.observed_star_count_min ||
                !system.observed_star_count_max ||
                *system.observed_star_count_min !=
                    *system.observed_star_count_max) {
                system.input.forced_reason_code = "host_missing";
            } else if (*system.observed_star_count_min != 1.0) {
                system.input.host_mode = HostMode::BinarySType;
                system.input.forced_reason_code = "binary_orbit_missing";
            } else if (stars.size() != 1) {
                system.input.forced_reason_code =
                    stars.empty() ? "host_missing" : "binary_orbit_missing";
            }
            if (system.input.forced_reason_code.empty()) {
                system.input.host_mode = HostMode::SingleStar;
                const DbBody& star = *stars.front();
                system.input.hosts.push_back(
                    {star.stable_key, star.mass_kg, star.radius_m, 0.0,
                     outer_limit_m});
                system.host_body_ids.emplace(star.stable_key, star.body_id);
            }
        } else {
            if (system.architecture == "single") {
                const auto primary = std::find_if(
                    stars.begin(), stars.end(), [](const DbBody* body) {
                        return body->role == "primary_star";
                    });
                if (stars.size() != 1 || primary == stars.end()) {
                    system.input.forced_reason_code = "host_missing";
                } else {
                    const DbBody& star = **primary;
                    system.input.host_mode = HostMode::SingleStar;
                    system.input.hosts.push_back(
                        {star.stable_key, star.mass_kg, star.radius_m, 0.0,
                         outer_limit_m});
                    system.host_body_ids.emplace(star.stable_key, star.body_id);
                }
            } else if (system.architecture == "binary_no_stable_zone") {
                system.input.host_mode = HostMode::BinarySType;
                system.input.forced_reason_code = "unstable_zone_empty";
            } else if (system.architecture == "binary_s_type" ||
                       system.architecture == "binary_p_type") {
                system.input.host_mode =
                    system.architecture == "binary_s_type"
                        ? HostMode::BinarySType
                        : HostMode::BinaryPType;
                const auto primary = std::find_if(
                    stars.begin(), stars.end(), [](const DbBody* body) {
                        return body->role == "primary_star";
                    });
                const auto secondary = std::find_if(
                    stars.begin(), stars.end(), [](const DbBody* body) {
                        return body->role == "secondary_star";
                    });
                if (stars.size() != 2 || primary == stars.end() ||
                    secondary == stars.end() || !barycenter) {
                    system.input.forced_reason_code = "binary_orbit_missing";
                } else {
                    const DbBody& p = **primary;
                    const DbBody& s = **secondary;
                    if (!p.orbit || !s.orbit ||
                        p.parent_key != barycenter->stable_key ||
                        s.parent_key != barycenter->stable_key ||
                        p.orbit->semi_major_axis_m <= 0.0 ||
                        s.orbit->semi_major_axis_m <= 0.0 ||
                        !std::isfinite(p.orbit->eccentricity) ||
                        !std::isfinite(s.orbit->eccentricity) ||
                        std::abs(p.orbit->eccentricity -
                                 s.orbit->eccentricity) >
                            1.0e-6 ||
                        !std::isfinite(p.mass_kg) ||
                        !std::isfinite(s.mass_kg) ||
                        p.mass_kg <= 0.0 || s.mass_kg <= 0.0) {
                        system.input.forced_reason_code =
                            "binary_orbit_inconsistent";
                    } else {
                        system.input.binary_primary_mass_kg = p.mass_kg;
                        system.input.binary_secondary_mass_kg = s.mass_kg;
                        system.input.binary_mass_fraction =
                            std::min(p.mass_kg, s.mass_kg) /
                            (p.mass_kg + s.mass_kg);
                        system.input.binary_separation_m =
                            p.orbit->semi_major_axis_m +
                            s.orbit->semi_major_axis_m;
                        system.input.binary_eccentricity =
                            (p.orbit->eccentricity +
                             s.orbit->eccentricity) *
                            0.5;
                        if (system.input.host_mode == HostMode::BinarySType) {
                            system.input.hosts.push_back(
                                {p.stable_key, p.mass_kg, p.radius_m, 0.0,
                                 outer_limit_m});
                            system.input.hosts.push_back(
                                {s.stable_key, s.mass_kg, s.radius_m, 0.0,
                                 outer_limit_m});
                            system.host_body_ids.emplace(p.stable_key,
                                                         p.body_id);
                            system.host_body_ids.emplace(s.stable_key,
                                                         s.body_id);
                        } else {
                            const double total_mass = p.mass_kg + s.mass_kg;
                            const double bary_mass =
                                barycenter->mass_kg > 0.0
                                    ? barycenter->mass_kg
                                    : total_mass;
                            const double radius =
                                std::max(p.radius_m, s.radius_m);
                            system.input.hosts.push_back(
                                {barycenter->stable_key, bary_mass, radius,
                                 0.0, outer_limit_m});
                            system.host_body_ids.emplace(
                                barycenter->stable_key, barycenter->body_id);
                        }
                    }
                }
            } else {
                error_out = "unsupported V011 binary architecture";
                return false;
            }
        }

        for (const auto& body : bodies) {
            if (body.type_key != "planet") continue;
            if (!body.orbit) {
                system.input.forced_reason_code = "invalid_orbit_input";
                continue;
            }
            if (body.stable_key.ends_with("|PLANET-UNNAMED") ||
                body.parent_key.empty()) {
                system.input.forced_reason_code = "invalid_orbit_input";
                continue;
            }
            system.input.planet_orbits.push_back(
                {body.stable_key, body.parent_key,
                 body.orbit->semi_major_axis_m, body.orbit->eccentricity});
        }
    }
    return true;
}

bool load_system_batch(catalog::ICatalogConnection& connection,
                       const StageSource& source, const Constants& constants,
                       const universe_generation::population::
                           GenerationConstants& population_constants,
                       const Config& policy, std::uint64_t first,
                       std::uint64_t last, std::vector<DbSystem>& systems,
                       std::string& error_out) {
    if (first <= 101) {
        const std::uint64_t observed_last = std::min<std::uint64_t>(last, 101);
        if (!load_observed_systems(connection, first, observed_last, systems,
                                   error_out)) {
            return false;
        }
    }
    if (last > 101) {
        if (!source.expansion) {
            error_out = "V010 expansion is required for synthetic systems";
            return false;
        }
        const std::uint64_t synthetic_first = std::max<std::uint64_t>(first, 102);
        if (!load_synthetic_systems(connection, *source.expansion,
                                     synthetic_first, last, systems,
                                     error_out)) {
            return false;
        }
    }
    if (systems.size() != last - first + 1) {
        error_out = "asteroid system enumeration is incomplete or duplicated";
        return false;
    }
    std::sort(systems.begin(), systems.end(),
              [](const DbSystem& lhs, const DbSystem& rhs) {
                  return lhs.ordinal < rhs.ordinal;
              });
    for (std::size_t i = 0; i < systems.size(); ++i) {
        if (systems[i].ordinal != first + i) {
            error_out = "asteroid system ordinal is not contiguous";
            return false;
        }
    }
    if (!load_bodies(connection, systems,
                     constants.astronomical_unit_m * 1000.0, source,
                     population_constants,
                     error_out)) {
        return false;
    }
    for (auto& system : systems) {
        if (!generate_system(system.input, policy, constants,
                             system.generated, error_out)) {
            error_out = "asteroid generation failed for " + system.stable_key +
                        ": " + error_out;
            return false;
        }
    }
    return true;
}

std::string generation_parameters(const Config& policy,
                                 std::string_view config_identity,
                                 std::string_view source_identity) {
    return std::format(
        "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\","
        "\"seed\":{},\"source_identity\":\"{}\"}}",
        config_identity, policy.policy_version, policy.seed, source_identity);
}

std::string batch_hash(const Context& context,
                       const std::vector<DbSystem>& systems,
                       std::uint64_t first, std::uint64_t last) {
    std::string canonical = std::format(
        "k1007-asteroid-batch-v1\nconfig_identity={}\nsource_identity={}\n"
        "first_ordinal={}\nlast_ordinal={}\n",
        context.config_identity, context.source.identity, first,
        last);
    for (const auto& system : systems) {
        canonical += std::format(
            "system_ordinal={}\nstable_key={}\nsource_input_hash={}\n"
            "canonical_hash={}\n",
            system.ordinal,
            generation::escape_identity(system.generated.stable_key),
            system.generated.source_input_hash,
            system.generated.canonical_hash);
    }
    return hash_text(canonical);
}

bool system_batch_counts(const std::vector<DbSystem>& systems,
                         ApplyReport& report) {
    report.systems_evaluated = systems.size();
    for (const auto& system : systems) {
        report.fields_created += system.generated.fields.size();
        if (system.generated.fields.empty()) ++report.zero_or_deferred;
        for (const auto& field : system.generated.fields) {
            report.pockets_created += field.pockets.size();
            for (const auto& pocket : field.pockets)
                report.nodes_created += pocket.nodes.size();
        }
    }
    return true;
}

bool verify_run_prefix(catalog::ICatalogConnection& connection,
                       const Context& context, const Config& policy,
                       ApplyReport& report, std::string& error_out) {
    if (context.completed_through == 0) return true;
    std::uint64_t next = 1;
    while (next <= context.completed_through) {
        std::vector<DbValue> batch;
        if (!query_one(
                connection,
                "SELECT first_ordinal, last_ordinal, system_count, field_count, "
                "pocket_count, node_count, canonical_hash "
                "FROM asteroid_generation_batches "
                "WHERE asteroid_run_id = ? AND first_ordinal = ?",
                {DbParam::make_integer(context.asteroid_run_id),
                 DbParam::make_uint64(next)},
                batch, error_out) ||
            batch.size() != 7 || !integer(batch[0]) || !integer(batch[1]) ||
            !integer(batch[2]) || !integer(batch[3]) || !integer(batch[4]) ||
            !integer(batch[5]) || !text(batch[6])) {
            if (error_out.empty())
                error_out = "asteroid batch ledger has a gap or malformed row";
            return false;
        }
        const auto first = static_cast<std::uint64_t>(*integer(batch[0]));
        const auto last = static_cast<std::uint64_t>(*integer(batch[1]));
        const auto count = static_cast<std::uint64_t>(*integer(batch[2]));
        if (first != next || last < first || last > context.completed_through ||
            count != last - first + 1 || count > 4096) {
            error_out = "asteroid batch range conflicts with its checkpoint";
            return false;
        }
        std::vector<DbSystem> systems;
        if (!load_system_batch(connection, context.source, context.constants,
                               context.population_constants, policy, first,
                               last, systems, error_out)) {
            return false;
        }
        ApplyReport recomputed_counts;
        system_batch_counts(systems, recomputed_counts);
        if (recomputed_counts.fields_created !=
                static_cast<std::size_t>(*integer(batch[3])) ||
            recomputed_counts.pockets_created !=
                static_cast<std::size_t>(*integer(batch[4])) ||
            recomputed_counts.nodes_created !=
                static_cast<std::size_t>(*integer(batch[5]))) {
            error_out = "asteroid batch definition counts conflict with ledger";
            return false;
        }
        std::vector<std::vector<DbValue>> stored_systems;
        if (!query(
                connection,
                "SELECT system_id, system_ordinal, stable_key, outcome_code, "
                "reason_code, "
                "requested_field_count, rejected_field_count, "
                "generated_field_count, source_input_hash, canonical_text, "
                "canonical_hash, "
                "asteroid_completion_id FROM asteroid_system_completions "
                "WHERE asteroid_run_id = ? AND system_ordinal BETWEEN ? AND ? "
                "ORDER BY system_ordinal",
                {DbParam::make_integer(context.asteroid_run_id),
                 DbParam::make_uint64(first), DbParam::make_uint64(last)},
                stored_systems, error_out)) {
            return false;
        }
        if (stored_systems.size() != systems.size()) {
            error_out = "asteroid system completion ledger has missing/extra rows";
            return false;
        }
        std::vector<std::int64_t> completion_ids;
        completion_ids.reserve(systems.size());
        for (std::size_t i = 0; i < systems.size(); ++i) {
            const auto& row = stored_systems[i];
            const auto& generated = systems[i].generated;
            const DbParam expected_reason = generated.reason_code.empty()
                                                ? DbParam::null()
                                                : DbParam::make_text(
                                                      generated.reason_code);
            const bool reason_matches =
                expected_reason.kind == DbParam::Kind::Null
                    ? row.size() == 12 && row[4].kind == DbValue::Kind::Null
                    : row.size() == 12 && text(row[4]) &&
                          *text(row[4]) == expected_reason.text;
            if (row.size() != 12 || !integer(row[0]) || !integer(row[1]) ||
                !text(row[2]) || !text(row[3]) || !integer(row[5]) ||
                !integer(row[6]) || !integer(row[7]) || !text(row[8]) ||
                !text(row[9]) || !text(row[10]) || !integer(row[11]) ||
                *integer(row[0]) != systems[i].system_id ||
                static_cast<std::uint64_t>(*integer(row[1])) !=
                    systems[i].ordinal ||
                *text(row[2]) != generated.stable_key ||
                *text(row[3]) != generated.outcome_code || !reason_matches ||
                static_cast<std::size_t>(*integer(row[5])) !=
                    generated.requested_field_count ||
                static_cast<std::size_t>(*integer(row[6])) !=
                    generated.rejected_field_count ||
                static_cast<std::size_t>(*integer(row[7])) !=
                    generated.fields.size() ||
                *text(row[8]) != generated.source_input_hash ||
                *text(row[9]) != generated.canonical_text ||
                *text(row[10]) != generated.canonical_hash) {
                error_out = "asteroid system content conflicts at ordinal " +
                            std::to_string(systems[i].ordinal);
                return false;
            }
            completion_ids.push_back(*integer(row[11]));
        }

        std::string placeholders;
        std::vector<DbParam> ids;
        for (std::size_t i = 0; i < completion_ids.size(); ++i) {
            if (i != 0) placeholders += ',';
            placeholders += '?';
            ids.push_back(DbParam::make_integer(completion_ids[i]));
        }
        std::string sql =
            "SELECT c.asteroid_completion_id, f.stable_key, f.canonical_text, "
            "f.canonical_hash, p.stable_key, p.canonical_text, p.canonical_hash, "
            "n.stable_key, n.canonical_text, n.canonical_hash "
            "FROM asteroid_system_completions c "
            "LEFT JOIN asteroid_fields f "
            "ON f.asteroid_completion_id = c.asteroid_completion_id "
            "LEFT JOIN asteroid_resource_pockets p "
            "ON p.asteroid_field_id = f.asteroid_field_id "
            "LEFT JOIN asteroid_mineable_nodes n "
            "ON n.asteroid_pocket_id = p.asteroid_pocket_id "
            "WHERE c.asteroid_completion_id IN (" +
            placeholders +
            ") ORDER BY c.asteroid_completion_id, f.stable_key, p.stable_key, "
            "n.stable_key";
        std::vector<std::vector<DbValue>> definition_rows;
        if (!query(connection, sql, ids, definition_rows, error_out)) return false;
        std::multiset<std::string> actual;
        for (const auto& row : definition_rows) {
            if (row.size() != 10 || !integer(row[0])) {
                error_out = "malformed asteroid definition verification row";
                return false;
            }
            const auto field_key = text(row[1]);
            const auto field_text = text(row[2]);
            const auto field_hash = text(row[3]);
            const auto pocket_key = text(row[4]);
            const auto pocket_text = text(row[5]);
            const auto pocket_hash = text(row[6]);
            const auto node_key = text(row[7]);
            const auto node_text = text(row[8]);
            const auto node_hash = text(row[9]);
            std::string encoded = std::to_string(*integer(row[0])) + "|";
            if (field_key && field_text && field_hash)
                encoded += *field_key + "|" + *field_text + "|" + *field_hash;
            if (pocket_key && pocket_text && pocket_hash)
                encoded += "|" + *pocket_key + "|" + *pocket_text + "|" +
                           *pocket_hash;
            if (node_key && node_text && node_hash)
                encoded += "|" + *node_key + "|" + *node_text + "|" +
                           *node_hash;
            actual.insert(std::move(encoded));
        }
        std::multiset<std::string> expected;
        for (std::size_t i = 0; i < systems.size(); ++i) {
            const auto& system = systems[i];
            const std::string completion =
                std::to_string(completion_ids[i]) + "|";
            if (system.generated.fields.empty()) {
                expected.insert(completion);
                continue;
            }
            for (const auto& field : system.generated.fields) {
                for (const auto& pocket : field.pockets) {
                    for (const auto& node : pocket.nodes) {
                        expected.insert(completion + field.stable_key + "|" +
                                        field.canonical_text + "|" +
                                        field.canonical_hash + "|" +
                                        pocket.stable_key + "|" +
                                        pocket.canonical_text + "|" +
                                        pocket.canonical_hash + "|" +
                                        node.stable_key + "|" +
                                        node.canonical_text + "|" +
                                        node.canonical_hash);
                    }
                }
            }
        }
        if (actual != expected) {
            error_out = "asteroid field/pocket/node definitions conflict with "
                        "their canonical generator outputs";
            return false;
        }
        if (batch_hash(context, systems, first, last) != *text(batch[6])) {
            error_out = "asteroid batch canonical hash does not recompute";
            return false;
        }
        next = last + 1;
    }
    if (next != context.completed_through + 1) {
        error_out = "asteroid batch ledger does not reach its checkpoint";
        return false;
    }
    report.completed_through = context.completed_through;
    return true;
}

bool load_run(catalog::ICatalogConnection& connection,
              const Config& policy, const Context& context,
              std::int64_t& generation_run_id,
              std::int64_t& asteroid_run_id,
              std::uint64_t& completed_through, bool& found,
              std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(
            connection,
            "SELECT asteroid_run_id, generation_run_id, config_identity, "
            "source_identity, requested_target, completed_through, status "
            "FROM asteroid_generation_runs WHERE generator_key = ? "
            "AND generator_version = ? AND policy_version = ? AND seed = ?",
            {DbParam::make_text(kGeneratorKey),
             DbParam::make_text(kAlgorithmVersion),
             DbParam::make_text(policy.policy_version),
             DbParam::make_uint64(policy.seed)},
            rows, error_out)) {
        return false;
    }
    std::vector<std::vector<DbValue>> generation_rows;
    if (!query(
            connection,
            "SELECT run_id, parameters FROM generation_runs WHERE "
            "generator_key = ? AND generator_version = ? AND seed = ?",
            {DbParam::make_text(kGeneratorKey),
             DbParam::make_text(kAlgorithmVersion),
             DbParam::make_uint64(policy.seed)},
            generation_rows, error_out)) {
        return false;
    }
    found = !rows.empty();
    if (rows.empty()) {
        if (!generation_rows.empty()) {
            error_out = "orphan asteroid generation_runs row is not adoptable";
            return false;
        }
        completed_through = 0;
        return true;
    }
    if (rows.size() != 1 || rows[0].size() != 7 ||
        !integer(rows[0][0]) || !integer(rows[0][1]) ||
        !text(rows[0][2]) || !text(rows[0][3]) ||
        !integer(rows[0][4]) || !integer(rows[0][5]) ||
        !text(rows[0][6]) || generation_rows.size() != 1 ||
        generation_rows[0].size() != 2 || !integer(generation_rows[0][0]) ||
        !text(generation_rows[0][1])) {
        error_out = "asteroid generation run is ambiguous or malformed";
        return false;
    }
    asteroid_run_id = *integer(rows[0][0]);
    generation_run_id = *integer(rows[0][1]);
    completed_through = static_cast<std::uint64_t>(*integer(rows[0][5]));
    const auto requested = static_cast<std::uint64_t>(*integer(rows[0][4]));
    const std::string expected_parameters =
        generation_parameters(policy, context.config_identity,
                              context.source.identity);
    if (*integer(generation_rows[0][0]) != generation_run_id ||
        *text(generation_rows[0][1]) != expected_parameters ||
        *text(rows[0][2]) != context.config_identity ||
        *text(rows[0][3]) != context.source.identity ||
        *text(rows[0][6]) == "failed" || requested < completed_through ||
        context.target < requested) {
        error_out = "asteroid seed/policy/source conflicts with durable run";
        return false;
    }
    return true;
}

bool write(catalog::ICatalogConnection& connection, std::string_view sql,
           const std::vector<DbParam>& params, std::int64_t* last_insert_id,
           std::size_t& writes, std::size_t fault_after,
           std::string& error_out) {
    if (!execute(connection, sql, params, last_insert_id, error_out))
        return false;
    ++writes;
    if (fault_after != 0 && writes == fault_after) {
        error_out = "injected failure after asteroid write statement";
        return false;
    }
    return true;
}

bool insert_definitions(catalog::ICatalogConnection& connection,
                       std::int64_t asteroid_run_id, std::int64_t completion_id,
                       const DbSystem& system, const Context& context,
                       const Config& policy, std::size_t& writes,
                       std::size_t fault_after, std::string& error_out) {
    for (const auto& field : system.generated.fields) {
        const auto host = system.host_body_ids.find(field.host_key);
        if (host == system.host_body_ids.end()) {
            error_out = "generated asteroid host has no database body mapping";
            return false;
        }
        std::int64_t field_id = 0;
        const std::string frame =
            field.host_mode == HostMode::BinaryPType
                ? "system_barycenter"
                : "stellar_component";
        if (!write(
                connection,
                "INSERT INTO asteroid_fields "
                "(asteroid_run_id, asteroid_completion_id, system_id, stable_key, "
                "host_body_id, host_stable_key, host_mode, reference_frame, "
                "seed, semi_major_axis_m, eccentricity, inclination_deg, "
                "lon_asc_node_deg, arg_periapsis_deg, mean_anomaly_at_epoch_deg, "
                "epoch_game_us, mu_m3_s2, period_seconds, width_fraction, "
                "angular_extent_deg, source_input_hash, canonical_text, "
                "canonical_hash) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                "?, ?, ?, ?, ?)",
                {DbParam::make_integer(asteroid_run_id),
                 DbParam::make_integer(completion_id),
                 DbParam::make_integer(system.system_id),
                 DbParam::make_text(field.stable_key),
                 DbParam::make_integer(host->second),
                 DbParam::make_text(field.host_key),
                 DbParam::make_text(std::string(to_string(field.host_mode))),
                 DbParam::make_text(frame), DbParam::make_uint64(field.seed),
                 DbParam::make_number(field.orbit.semi_major_axis_m),
                 DbParam::make_number(field.orbit.eccentricity),
                 DbParam::make_number(field.orbit.inclination_deg),
                 DbParam::make_number(
                     field.orbit.longitude_ascending_node_deg),
                 DbParam::make_number(field.orbit.argument_periapsis_deg),
                 DbParam::make_number(
                     field.orbit.mean_anomaly_at_epoch_deg),
                 DbParam::make_integer(field.orbit.epoch_game_us),
                 DbParam::make_number(field.orbit.mu_m3_s2),
                 DbParam::make_number(field.orbit.period_seconds),
                 DbParam::make_number(field.width_fraction),
                  DbParam::make_number(field.angular_extent_deg),
                  DbParam::make_text(system.generated.source_input_hash),
                  DbParam::make_text(field.canonical_text),
                  DbParam::make_text(field.canonical_hash)},
                &field_id, writes, fault_after, error_out)) {
            return false;
        }
        for (const auto& pocket : field.pockets) {
            std::int64_t pocket_id = 0;
            if (!write(
                    connection,
                    "INSERT INTO asteroid_resource_pockets "
                    "(asteroid_field_id, stable_key, seed, resource_kind, "
                    "inner_axis_m, outer_axis_m, center_mean_anomaly_deg, "
                    "angular_extent_deg, abundance_factor, canonical_text, "
                    "canonical_hash) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                    {DbParam::make_integer(field_id),
                     DbParam::make_text(pocket.stable_key),
                     DbParam::make_uint64(pocket.seed),
                     DbParam::make_text(std::string(to_string(pocket.resource))),
                     DbParam::make_number(pocket.inner_axis_m),
                     DbParam::make_number(pocket.outer_axis_m),
                     DbParam::make_number(pocket.center_mean_anomaly_deg),
                     DbParam::make_number(pocket.angular_extent_deg),
                     DbParam::make_number(pocket.abundance_factor),
                     DbParam::make_text(pocket.canonical_text),
                     DbParam::make_text(pocket.canonical_hash)},
                    &pocket_id, writes, fault_after, error_out)) {
                return false;
            }
            for (const auto& node : pocket.nodes) {
                std::int64_t node_id = 0;
                const Orbit& orbit = node.orbit;
                if (!write(
                        connection,
                        "INSERT INTO asteroid_mineable_nodes "
                        "(asteroid_run_id, asteroid_field_id, asteroid_pocket_id, "
                        "system_id, stable_key, host_body_id, seed, resource_kind, "
                        "initial_quantity_kg, radial_fraction, angular_offset_deg, "
                        "semi_major_axis_m, eccentricity, inclination_deg, "
                        "lon_asc_node_deg, arg_periapsis_deg, "
                        "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, "
                        "period_seconds, source_input_hash, canonical_text, "
                        "canonical_hash) "
                        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                        "?, ?, ?, ?, ?, ?, ?)",
                        {DbParam::make_integer(asteroid_run_id),
                         DbParam::make_integer(field_id),
                         DbParam::make_integer(pocket_id),
                         DbParam::make_integer(system.system_id),
                         DbParam::make_text(node.stable_key),
                         DbParam::make_integer(host->second),
                         DbParam::make_uint64(node.seed),
                         DbParam::make_text(
                             std::string(to_string(node.resource))),
                         DbParam::make_number(node.initial_quantity_kg),
                         DbParam::make_number(node.radial_fraction),
                         DbParam::make_number(node.angular_offset_deg),
                         DbParam::make_number(orbit.semi_major_axis_m),
                         DbParam::make_number(orbit.eccentricity),
                         DbParam::make_number(orbit.inclination_deg),
                         DbParam::make_number(
                             orbit.longitude_ascending_node_deg),
                         DbParam::make_number(orbit.argument_periapsis_deg),
                         DbParam::make_number(
                             orbit.mean_anomaly_at_epoch_deg),
                         DbParam::make_integer(orbit.epoch_game_us),
                         DbParam::make_number(orbit.mu_m3_s2),
                         DbParam::make_number(orbit.period_seconds),
                         DbParam::make_text(system.generated.source_input_hash),
                         DbParam::make_text(node.canonical_text),
                         DbParam::make_text(node.canonical_hash)},
                        &node_id, writes, fault_after, error_out)) {
                    return false;
                }
                if (!write(
                        connection,
                        "INSERT INTO asteroid_node_runtime_state "
                        "(asteroid_node_id, available_quantity_kg, state, "
                        "next_respawn_game_us, runtime_policy_version, version) "
                        "VALUES (?, ?, 'available', NULL, 'fixed-cooldown-v1', 0)",
                        {DbParam::make_integer(node_id),
                         DbParam::make_number(node.initial_quantity_kg)},
                        nullptr, writes, fault_after, error_out)) {
                    return false;
                }
            }
        }
    }
    (void)context;
    (void)policy;
    return true;
}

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

} // namespace

ApplyReport apply_asteroid_batch(catalog::ICatalogConnection& connection,
                                 const ApplyRequest& request) {
    ApplyReport report;
    report.requested_target = request.target_system_count;
    std::string error;
    if (!request.policy.validate(error) || request.batch_size == 0 ||
        request.batch_size > 4096 ||
        request.target_system_count > 1'000'000 ||
        (request.apply_authorized &&
         !is_sha256(request.approved_batch_hash)) ||
        (!request.apply_authorized &&
         !request.approved_batch_hash.empty())) {
        report.error = error.empty()
                           ? "invalid asteroid apply request or approval token"
                           : error;
        return report;
    }
    if (!verify_database(connection, error) ||
        !verify_observed_baseline(connection, error)) {
        report.error = error;
        return report;
    }
    Context context;
    if (!load_constants(connection, context.constants,
                        context.population_constants,
                        context.source.population_config, error) ||
        !load_stage_source(connection, request.target_system_count,
                           context.source, context.target,
                           context.population_constants, error)) {
        report.error = error;
        return report;
    }
    context.config_identity =
        hash_text(request.policy.canonical_text() +
                  context.constants.canonical_text());
    report.requested_target = context.target;
    report.config_identity = context.config_identity;
    report.source_identity = context.source.identity;

    bool run_found = false;
    if (!load_run(connection, request.policy, context,
                  context.generation_run_id, context.asteroid_run_id,
                  context.completed_through, run_found, error)) {
        report.error = error;
        return report;
    }
    if (context.completed_through > context.target) {
        report.error = "asteroid target cannot shrink an existing completion run";
        return report;
    }
    if (run_found &&
        !verify_run_prefix(connection, context, request.policy, report, error)) {
        report.error = error;
        return report;
    }
    if (context.completed_through == context.target) {
        report.completed_through = context.completed_through;
        report.idempotent = true;
        report.error.clear();
        return report;
    }
    context.first = context.completed_through + 1;
    context.last = std::min<std::uint64_t>(
        context.target, context.first + request.batch_size - 1);
    if (!load_system_batch(connection, context.source, context.constants,
                           context.population_constants, request.policy,
                           context.first, context.last,
                           context.systems, error)) {
        report.error = error;
        return report;
    }
    report.first_ordinal = context.first;
    report.last_ordinal = context.last;
    system_batch_counts(context.systems, report);
    report.batch_hash =
        batch_hash(context, context.systems, context.first, context.last);
    if (!request.apply_authorized) {
        report.error.clear();
        return report;
    }
    if (request.approved_batch_hash != report.batch_hash) {
        report.error = "approved batch hash does not match the fresh preview";
        return report;
    }

    if (!connection.begin(error)) {
        report.error = "cannot begin asteroid batch transaction: " + error;
        return report;
    }
    std::size_t writes = 0;
    auto fail = [&](std::string reason) {
        rollback(connection, report.error, std::move(reason));
        return report;
    };
    if (run_found) {
        std::vector<DbValue> locked;
        if (!query_one(
                connection,
                "SELECT completed_through FROM asteroid_generation_runs "
                "WHERE asteroid_run_id = ? FOR UPDATE",
                {DbParam::make_integer(context.asteroid_run_id)}, locked,
                error) ||
            locked.size() != 1 || !integer(locked[0]) ||
            static_cast<std::uint64_t>(*integer(locked[0])) !=
                context.completed_through) {
            return fail("asteroid checkpoint changed during apply; refusing replay");
        }
    } else {
        std::vector<std::vector<DbValue>> orphan;
        if (!query(
                connection,
                "SELECT run_id FROM generation_runs WHERE generator_key = ? "
                "AND generator_version = ? AND seed = ?",
                {DbParam::make_text(kGeneratorKey),
                 DbParam::make_text(kAlgorithmVersion),
                 DbParam::make_uint64(request.policy.seed)},
                orphan, error)) {
            return fail("cannot verify asteroid generation-run identity: " +
                        error);
        }
        if (!orphan.empty()) {
            return fail("orphan asteroid generation_runs row appeared during apply");
        }
    }

    // Close the preview-to-transaction race: re-read pinned stage identities,
    // constants and the exact candidate batch after the transaction begins.
    // The approval authorizes these bytes only, not a stale preview.
    Context transactional_context;
    if (!verify_database(connection, error) ||
        !verify_observed_baseline(connection, error) ||
        !load_constants(connection, transactional_context.constants,
                        transactional_context.population_constants,
                        transactional_context.source.population_config,
                        error) ||
        !load_stage_source(connection, request.target_system_count,
                           transactional_context.source,
                           transactional_context.target,
                           transactional_context.population_constants,
                           error)) {
        return fail("transactional asteroid preflight failed: " + error);
    }
    transactional_context.config_identity =
        hash_text(request.policy.canonical_text() +
                  transactional_context.constants.canonical_text());
    transactional_context.first = context.first;
    transactional_context.last = context.last;
    transactional_context.completed_through = context.completed_through;
    transactional_context.asteroid_run_id = context.asteroid_run_id;
    if (transactional_context.target != context.target ||
        transactional_context.config_identity != context.config_identity ||
        transactional_context.source.identity != context.source.identity ||
        !load_system_batch(
            connection, transactional_context.source,
            transactional_context.constants,
            transactional_context.population_constants, request.policy,
            context.first, context.last, transactional_context.systems,
            error) ||
        batch_hash(transactional_context, transactional_context.systems,
                   context.first, context.last) != request.approved_batch_hash) {
        return fail("approved asteroid batch changed before persistence: " +
                    error);
    }
    context.systems = std::move(transactional_context.systems);
    context.source = std::move(transactional_context.source);

    if (!run_found) {
        const std::string parameters = generation_parameters(
            request.policy, context.config_identity, context.source.identity);
        if (!write(
                connection,
                "INSERT INTO generation_runs (generator_key, generator_version, "
                "seed, parameters, status) VALUES (?, ?, ?, ?, 'running')",
                {DbParam::make_text(kGeneratorKey),
                 DbParam::make_text(kAlgorithmVersion),
                 DbParam::make_uint64(request.policy.seed),
                 DbParam::make_text(parameters)},
                &context.generation_run_id, writes, request.fault_after_writes,
                error)) {
            return fail("failed to create asteroid generation run: " + error);
        }
        if (!write(
                connection,
                "INSERT INTO asteroid_generation_runs "
                "(generation_run_id, generator_key, generator_version, "
                "policy_version, seed, config_identity, source_identity, "
                "requested_target, completed_through, batch_size, status) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 0, ?, 'running')",
                {DbParam::make_integer(context.generation_run_id),
                 DbParam::make_text(kGeneratorKey),
                 DbParam::make_text(kAlgorithmVersion),
                 DbParam::make_text(request.policy.policy_version),
                 DbParam::make_uint64(request.policy.seed),
                 DbParam::make_text(context.config_identity),
                 DbParam::make_text(context.source.identity),
                 DbParam::make_uint64(context.target),
                 DbParam::make_uint64(request.batch_size)},
                &context.asteroid_run_id, writes, request.fault_after_writes,
                error)) {
            return fail("failed to create asteroid completion ledger: " + error);
        }
    }

    for (const auto& system : context.systems) {
        std::int64_t completion_id = 0;
        const DbParam reason = system.generated.reason_code.empty()
                                   ? DbParam::null()
                                   : DbParam::make_text(
                                         system.generated.reason_code);
        if (!write(
                connection,
                "INSERT INTO asteroid_system_completions "
                "(asteroid_run_id, system_id, system_ordinal, stable_key, "
                "outcome_code, reason_code, requested_field_count, "
                "rejected_field_count, generated_field_count, source_input_hash, "
                "canonical_text, canonical_hash) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                {DbParam::make_integer(context.asteroid_run_id),
                 DbParam::make_integer(system.system_id),
                 DbParam::make_uint64(system.ordinal),
                 DbParam::make_text(system.generated.stable_key),
                 DbParam::make_text(system.generated.outcome_code), reason,
                 DbParam::make_uint64(
                     system.generated.requested_field_count),
                 DbParam::make_uint64(
                     system.generated.rejected_field_count),
                 DbParam::make_uint64(system.generated.fields.size()),
                 DbParam::make_text(system.generated.source_input_hash),
                 DbParam::make_text(system.generated.canonical_text),
                 DbParam::make_text(system.generated.canonical_hash)},
                &completion_id, writes, request.fault_after_writes, error)) {
            return fail("failed to persist asteroid system outcome: " + error);
        }
        if (!insert_definitions(connection, context.asteroid_run_id,
                                completion_id, system, context, request.policy,
                                writes, request.fault_after_writes, error)) {
            return fail("failed to persist asteroid definitions: " + error);
        }
    }
    if (!write(
            connection,
            "INSERT INTO asteroid_generation_batches "
            "(asteroid_run_id, first_ordinal, last_ordinal, system_count, "
            "field_count, pocket_count, node_count, canonical_hash) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
            {DbParam::make_integer(context.asteroid_run_id),
             DbParam::make_uint64(context.first),
             DbParam::make_uint64(context.last),
             DbParam::make_uint64(report.systems_evaluated),
             DbParam::make_uint64(report.fields_created),
             DbParam::make_uint64(report.pockets_created),
             DbParam::make_uint64(report.nodes_created),
             DbParam::make_text(report.batch_hash)},
            nullptr, writes, request.fault_after_writes, error)) {
        return fail("failed to persist asteroid batch ledger: " + error);
    }
    const std::string status =
        context.last == context.target ? "completed" : "running";
    if (!write(
            connection,
            "UPDATE asteroid_generation_runs SET completed_through = ?, "
            "requested_target = ?, batch_size = ?, status = ? "
            "WHERE asteroid_run_id = ? AND completed_through = ?",
            {DbParam::make_uint64(context.last),
             DbParam::make_uint64(context.target),
             DbParam::make_uint64(request.batch_size),
             DbParam::make_text(status),
             DbParam::make_integer(context.asteroid_run_id),
             DbParam::make_uint64(context.completed_through)},
            nullptr, writes, request.fault_after_writes, error) ||
        !write(
            connection,
            "UPDATE generation_runs SET status = ?, completed_at = "
            "IF(? = 'completed', CURRENT_TIMESTAMP(6), NULL) WHERE run_id = ?",
            {DbParam::make_text(status), DbParam::make_text(status),
             DbParam::make_integer(context.generation_run_id)},
            nullptr, writes, request.fault_after_writes, error)) {
        return fail("failed to advance asteroid checkpoint: " + error);
    }
    if (!connection.commit(error)) {
        report.commit_outcome_unknown = true;
        report.error =
            "asteroid commit outcome is unknown; reconcile using a new "
            "connection before any retry: " +
            error;
        return report;
    }
    report.committed = true;
    report.completed_through = context.last;
    report.error.clear();
    return report;
}

} // namespace kepler::asteroids
