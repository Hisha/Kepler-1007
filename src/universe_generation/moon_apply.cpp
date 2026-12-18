#include "universe_generation/moon_apply.hpp"

#include "catalog/sha256.hpp"
#include "moons/moon_plan.hpp"
#include "universe_generation/population.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace kepler::universe_generation::population {
namespace {

using catalog::DbParam;
using catalog::DbValue;
using moons::GeneratedMoon;
using moons::MoonOutcomeDecision;
using moons::MoonPlanetInput;
using moons::MoonPopulationResult;
using moons::PlanetMoonOutcome;

struct PopulationRun {
    std::int64_t id{0};
    std::uint64_t through{101};
    std::uint64_t target{101};
    std::string config_identity;
    std::string status;
};

struct MoonRun {
    std::int64_t id{0};
    std::int64_t generation_run_id{0};
    std::uint64_t through{101};
    std::uint64_t target{101};
    std::string config_identity;
    std::string status;
};

struct SystemData {
    std::int64_t system_population_id{0};
    std::int64_t system_id{0};
    std::uint64_t ordinal{0};
    std::string designation;
    std::string architecture;
    std::size_t planet_count{0};
    std::vector<std::size_t> outcome_indices;
};

struct PlanetData {
    std::int64_t body_id{0};
    std::int64_t system_id{0};
    std::int64_t parent_body_id{0};
    std::uint64_t ordinal{0};
    std::string designation;
    MoonPlanetInput input;
};

struct BatchData {
    std::vector<SystemData> systems;
    std::vector<PlanetData> planets;
    std::vector<MoonPlanetInput> inputs;
    MoonPopulationResult generated;
    std::vector<std::string> system_hashes;
    std::string hash;
    std::size_t zero_or_skipped{0};
    std::size_t moon_count{0};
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
               const std::vector<DbParam>& params,
               std::vector<DbValue>& row_out, std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection, sql, params, rows, error_out)) return false;
    if (rows.size() != 1) {
        error_out = "synthetic moon preflight expected exactly one database row";
        return false;
    }
    row_out = std::move(rows.front());
    return true;
}

bool verify_schema(catalog::ICatalogConnection& connection,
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

bool verify_baseline(catalog::ICatalogConnection& connection,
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
            {"SELECT COUNT(*) FROM moon_population_entries e "
             "JOIN celestial_bodies b ON b.body_id = e.body_id "
             "JOIN generation_runs g ON g.run_id = e.generation_run_id "
             "WHERE b.type_key = 'moon' AND g.generator_key = 'moon-populate'",
             617},
            {"SELECT COUNT(*) FROM orbits o JOIN celestial_bodies b "
             "ON b.body_id = o.body_id JOIN body_provenance p "
             "ON p.body_id = b.body_id WHERE b.type_key = 'planet' "
             "AND p.origin = 'catalog'",
             211},
            {"SELECT COUNT(*) FROM orbit_solutions "
             "WHERE lifecycle_status = 'draft'",
             2},
            {"SELECT COUNT(*) FROM catalog_observations", 7679},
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
                    moons::MoonConstants& constants,
                    std::string& error_out) {
    std::vector<DbValue> row;
    if (!query_one(
            connection,
            "SELECT (SELECT value FROM game_constants WHERE "
            "constant_key = 'gravitational_constant'), "
            "(SELECT value FROM game_constants WHERE "
            "constant_key = 'earth_mass_kg')",
            {}, row, error_out) ||
        row.size() != 2 || !number(row[0]) || !number(row[1]) ||
        !std::isfinite(*number(row[0])) || !std::isfinite(*number(row[1])) ||
        *number(row[0]) <= 0.0 || *number(row[1]) <= 0.0 ||
        *number(row[0]) != 6.67430e-11 || *number(row[1]) != 5.9722e24) {
        if (error_out.empty())
            error_out = "pinned moon constants are missing or changed";
        return false;
    }
    constants.gravitational_constant_m3_kg1_s2 = *number(row[0]);
    constants.earth_mass_kg = *number(row[1]);
    return true;
}

bool load_population_run(catalog::ICatalogConnection& connection,
                         PopulationRun& run, std::string& error_out) {
    std::vector<DbValue> row;
    if (!query_one(
            connection,
            "SELECT population_run_id, generator_key, generator_version, "
            "policy_version, seed, completed_through, requested_target, "
            "config_identity, status FROM synthetic_population_runs "
            "WHERE generator_key = 'synthetic-populate'",
            {}, row, error_out) ||
        row.size() != 9 || !integer(row[0]) || !text(row[1]) ||
        !text(row[2]) || !text(row[3]) || !integer(row[4]) ||
        !integer(row[5]) || !integer(row[6]) || !text(row[7]) ||
        !text(row[8])) {
        if (error_out.empty())
            error_out = "one complete V2 population run is required";
        return false;
    }
    run.id = *integer(row[0]);
    run.through = static_cast<std::uint64_t>(*integer(row[5]));
    run.target = static_cast<std::uint64_t>(*integer(row[6]));
    run.config_identity = *text(row[7]);
    run.status = *text(row[8]);
    if (*text(row[1]) != kGeneratorKey ||
        *text(row[2]) != kAlgorithmVersion ||
        text(row[3])->empty() || *integer(row[4]) < 0 ||
        run.config_identity.size() != 64) {
        error_out = "V2 population generator identity is inconsistent";
        return false;
    }
    if (run.through < 101 || run.target < run.through ||
        run.status == "failed") {
        error_out = "V2 population run checkpoint/status is inconsistent";
        return false;
    }
    return true;
}

bool load_moon_run(catalog::ICatalogConnection& connection,
                   const PopulationRun& population_run,
                   const moons::MoonConfig& config, MoonRun& run,
                   bool& found, std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT moon_population_run_id, generation_run_id, generator_key, "
               "generator_version, policy_version, seed, config_identity, "
               "completed_through, requested_target, status "
               "FROM synthetic_moon_population_runs WHERE population_run_id = ?",
               {DbParam::make_integer(population_run.id)}, rows, error_out)) {
        return false;
    }
    if (rows.size() > 1) {
        error_out = "multiple generated-moon runs exist for the V2 population";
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
        error_out = "malformed generated-moon run ledger";
        return false;
    }
    run.id = *integer(row[0]);
    run.generation_run_id = *integer(row[1]);
    run.through = static_cast<std::uint64_t>(*integer(row[7]));
    run.target = static_cast<std::uint64_t>(*integer(row[8]));
    run.config_identity = *text(row[6]);
    run.status = *text(row[9]);
    if (*text(row[2]) != config.generator_key ||
        *text(row[3]) != config.algorithm_version ||
        *text(row[4]) != config.policy_version ||
        static_cast<std::uint64_t>(*integer(row[5])) != config.seed ||
        run.config_identity != config.config_identity() ||
        run.through > population_run.through || run.status == "failed") {
        error_out = "generated-moon seed/config/checkpoint conflict";
        return false;
    }
    return true;
}

bool load_constants_and_context(catalog::ICatalogConnection& connection,
                                const MoonApplyRequest& request,
                                PopulationRun& population_run,
                                moons::MoonConstants& constants,
                                std::uint64_t& target,
                                std::string& error_out) {
    std::vector<DbValue> database;
    if (!query_one(connection, "SELECT DATABASE()", {}, database, error_out) ||
        database.size() != 1 || !text(database[0]) ||
        *text(database[0]) != "kepler1007") {
        if (error_out.empty())
            error_out = "connected database must be local kepler1007";
        return false;
    }
    if (!verify_schema(connection, error_out) ||
        !verify_baseline(connection, error_out) ||
        !load_population_run(connection, population_run, error_out) ||
        !load_constants(connection, constants, error_out)) {
        return false;
    }
    target = request.target_system_count == 0 ? population_run.through
                                               : request.target_system_count;
    if (target < 101 || target > population_run.through ||
        target > population_run.target || target > 1'000'000) {
        error_out = "moon target must be within completed V2 population systems";
        return false;
    }
    return true;
}

std::string outcome_decision(MoonOutcomeDecision decision) {
    switch (decision) {
    case MoonOutcomeDecision::MoonsGenerated: return "moons_generated";
    case MoonOutcomeDecision::ZeroMoons: return "zero_moons";
    case MoonOutcomeDecision::Skipped: return "skipped";
    }
    return "skipped";
}

std::string optional_reason(const PlanetMoonOutcome& outcome) {
    return outcome.decision == MoonOutcomeDecision::Skipped
               ? outcome.reason_code
               : std::string{};
}

std::optional<std::string_view> warning_severity(std::string_view warning) {
    if (warning == "parent_radius_assumed" ||
        warning == "large_satellite_exception") {
        return "warn";
    }
    if (warning == "density_assumed" ||
        warning == "inclination_plane_assumed" ||
        warning == "synthetic_phase") {
        return "info";
    }
    return std::nullopt;
}

bool load_moon_batch(catalog::ICatalogConnection& connection,
                     const MoonApplyRequest& request,
                     const PopulationRun& population_run,
                     const moons::MoonConstants& constants,
                     std::uint64_t first, std::uint64_t last,
                     std::string_view config_identity, BatchData& batch,
                     std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!query(
            connection,
            "SELECT sp.system_population_id, sp.system_id, sp.system_ordinal, "
            "s.internal_designation, sp.architecture, p.body_id, "
            "p.local_designation, p.mass_kg, p.radius_m, o.parent_body_id, "
            "parent.type_key, parent.mass_kg, o.semi_major_axis_m, "
            "o.eccentricity, o.mu_m3_s2, o.epoch_game_us "
            ", m.body_id "
            "FROM synthetic_system_populations sp "
            "JOIN systems s ON s.system_id = sp.system_id "
            "LEFT JOIN celestial_bodies p ON p.system_id = sp.system_id "
            "AND p.type_key = 'planet' "
            "LEFT JOIN synthetic_body_metadata m ON m.body_id = p.body_id "
            "AND m.population_run_id = sp.population_run_id "
            "AND m.body_role = 'planet' "
            "LEFT JOIN orbits o ON o.body_id = p.body_id "
            "LEFT JOIN celestial_bodies parent ON parent.body_id = o.parent_body_id "
            "WHERE sp.population_run_id = ? AND sp.system_ordinal BETWEEN ? AND ? "
            "ORDER BY sp.system_ordinal, p.local_designation",
            {DbParam::make_integer(population_run.id),
             DbParam::make_uint64(first), DbParam::make_uint64(last)},
            rows, error_out)) {
        return false;
    }
    std::map<std::uint64_t, std::size_t> system_index;
    for (const auto& row : rows) {
        if (row.size() != 17 || !integer(row[0]) || !integer(row[1]) ||
            !integer(row[2]) || !text(row[3]) || !text(row[4])) {
            error_out = "malformed generated-moon V2 system/planet input row";
            return false;
        }
        const auto ordinal = static_cast<std::uint64_t>(*integer(row[2]));
        if (ordinal < first || ordinal > last) {
            error_out = "generated-moon input ordinal escaped requested batch";
            return false;
        }
        auto found = system_index.find(ordinal);
        if (found == system_index.end()) {
            SystemData system;
            system.system_population_id = *integer(row[0]);
            system.system_id = *integer(row[1]);
            system.ordinal = ordinal;
            system.designation = *text(row[3]);
            system.architecture = *text(row[4]);
            const auto idx = batch.systems.size();
            batch.systems.push_back(std::move(system));
            found = system_index.emplace(ordinal, idx).first;
        } else if (batch.systems[found->second].system_population_id !=
                       *integer(row[0]) ||
                   batch.systems[found->second].system_id != *integer(row[1]) ||
                   batch.systems[found->second].designation != *text(row[3]) ||
                   batch.systems[found->second].architecture != *text(row[4])) {
            error_out = "duplicate ordinal maps to conflicting V2 system identity";
            return false;
        }
        if (row[5].kind == DbValue::Kind::Null) continue;
        if (!integer(row[5]) || !text(row[6]) || !integer(row[16])) {
            error_out = "generated planet is missing its V2 metadata identity";
            return false;
        }
        const bool has_mass = number(row[7]).has_value();
        const bool has_radius = number(row[8]).has_value();
        const bool has_parent = integer(row[9]).has_value() &&
                               text(row[10]).has_value();
        const bool has_host_mass = has_parent && number(row[11]).has_value();
        const bool has_orbit = number(row[12]).has_value() &&
                               number(row[13]).has_value() &&
                               number(row[14]).has_value() &&
                               integer(row[15]).has_value();
        const std::int64_t parent_id =
            has_parent ? *integer(row[9]) : 0;
        const std::string parent_type =
            has_parent ? *text(row[10]) : std::string{};
        MoonPlanetInput input;
        input.system_designation = *text(row[3]);
        input.planet_designation = *text(row[6]);
        input.has_active_orbit = has_parent && has_orbit;
        input.has_planet_mass = has_mass;
        input.planet_mass_kg = has_mass ? *number(row[7]) : 0.0;
        input.has_planet_radius = has_radius;
        input.planet_radius_m = has_radius ? *number(row[8]) : 0.0;
        input.has_host_mass = has_host_mass;
        input.host_mass_kg = has_host_mass ? *number(row[11]) : 0.0;
        input.parent_is_single_star =
            *text(row[4]) == "single" && parent_type == "star";
        input.semi_major_axis_m = has_orbit ? *number(row[12]) : 0.0;
        input.eccentricity = has_orbit ? *number(row[13]) : 0.0;
        input.mu_m3_s2 = has_orbit ? *number(row[14]) : 0.0;
        input.epoch_game_us = has_orbit ? *integer(row[15]) : 0;
        PlanetData planet;
        planet.body_id = *integer(row[5]);
        planet.system_id = *integer(row[1]);
        planet.parent_body_id = parent_id;
        planet.ordinal = ordinal;
        planet.designation = *text(row[6]);
        planet.input = input;
        ++batch.systems[found->second].planet_count;
        batch.planets.push_back(std::move(planet));
        batch.inputs.push_back(std::move(input));
    }
    if (batch.systems.size() != last - first + 1) {
        error_out = "generated-moon system batch is missing completed V2 systems";
        return false;
    }
    for (std::size_t i = 0; i < batch.systems.size(); ++i) {
        if (batch.systems[i].ordinal != first + i) {
            error_out = "generated-moon system mapping is not contiguous";
            return false;
        }
    }
    if (!moons::generate_moon_population(batch.inputs, request.policy,
                                         constants, batch.generated,
                                         error_out)) {
        return false;
    }
    if (batch.generated.config_identity != request.policy.config_identity()) {
        error_out = "generated moon result has an unexpected config identity";
        return false;
    }
    std::map<std::string, std::size_t> planet_index;
    for (std::size_t i = 0; i < batch.planets.size(); ++i) {
        planet_index.emplace(batch.planets[i].input.system_designation + "/" +
                                 batch.planets[i].designation,
                             i);
    }
    for (std::size_t i = 0; i < batch.generated.outcomes.size(); ++i) {
        const PlanetMoonOutcome& outcome = batch.generated.outcomes[i];
        const auto it = planet_index.find(outcome.system_designation + "/" +
                                          outcome.planet_designation);
        if (it == planet_index.end()) {
            error_out = "moon engine returned an unknown generated planet";
            return false;
        }
        const std::size_t planet_i = it->second;
        const auto sys = system_index.find(batch.planets[planet_i].ordinal);
        if (sys == system_index.end()) {
            error_out = "generated moon outcome has no V2 system completion";
            return false;
        }
        batch.systems[sys->second].outcome_indices.push_back(i);
        if (outcome.decision != MoonOutcomeDecision::MoonsGenerated)
            ++batch.zero_or_skipped;
        batch.moon_count += outcome.moons.size();
    }
    batch.system_hashes.reserve(batch.systems.size());
    for (const SystemData& system : batch.systems) {
        std::string canonical = std::format(
            "ordinal={}\nsystem={}\nplanet_count={}\n",
            system.ordinal, system.designation, system.planet_count);
        for (const std::size_t outcome_i : system.outcome_indices) {
            const PlanetMoonOutcome& outcome =
                batch.generated.outcomes[outcome_i];
            canonical += std::format(
                "planet={}\ndecision={}\nreason={}\ninputs_hash={}\n",
                outcome.planet_designation, outcome_decision(outcome.decision),
                optional_reason(outcome), outcome.inputs_hash);
            for (const GeneratedMoon& moon : outcome.moons) {
                canonical += std::format("moon_seed={}\nmoon_hash={}\n",
                                         moon.moon_seed, moon.canonical_hash);
            }
        }
        batch.system_hashes.push_back(catalog::Sha256::hex_of(canonical));
    }
    std::string batch_text = std::format(
        "k1007-synthetic-moon-batch-v1\nconfig_identity={}\n"
        "population_config_identity={}\nfirst_ordinal={}\nlast_ordinal={}\n",
        config_identity, population_run.config_identity, first, last);
    for (const std::string& hash : batch.system_hashes)
        batch_text += hash + "\n";
    batch.hash = catalog::Sha256::hex_of(batch_text);
    return true;
}

bool insert_moon_warning(catalog::ICatalogConnection& connection,
                         std::int64_t entry_id, std::string_view warning,
                         std::string& error_out) {
    const auto severity = warning_severity(warning);
    if (!severity) {
        error_out = "moon engine returned an unclassified warning code: " +
                    std::string(warning);
        return false;
    }
    return execute(
        connection,
        "INSERT INTO moon_population_warnings "
        "(entry_id, warning_code, severity) VALUES (?, ?, ?)",
        {DbParam::make_integer(entry_id),
         DbParam::make_text(std::string(warning)),
         DbParam::make_text(std::string(*severity))},
        nullptr, error_out);
}

bool persist_outcome(catalog::ICatalogConnection& connection,
                     std::int64_t generation_run_id,
                     const PlanetData& planet,
                     const PlanetMoonOutcome& outcome,
                     const moons::MoonConfig& config,
                     std::size_t& moons_created,
                     std::size_t& orbits_created,
                     std::string& error_out) {
    std::vector<std::vector<DbValue>> existing;
    if (!query(connection,
               "SELECT outcome_id FROM moon_population_outcomes "
               "WHERE generation_run_id = ? AND parent_body_id = ?",
               {DbParam::make_integer(generation_run_id),
                DbParam::make_integer(planet.body_id)},
               existing, error_out)) {
        return false;
    }
    if (!existing.empty()) {
        error_out = "moon outcome exists beyond the durable synthetic checkpoint";
        return false;
    }
    if (!execute(
            connection,
            "INSERT INTO moon_population_outcomes "
            "(generation_run_id, parent_body_id, decision, reason_code, "
            "moon_count, inputs_hash, notes) VALUES (?, ?, ?, ?, ?, ?, ?)",
            {DbParam::make_integer(generation_run_id),
             DbParam::make_integer(planet.body_id),
             DbParam::make_text(outcome_decision(outcome.decision)),
             outcome.decision == MoonOutcomeDecision::Skipped
                 ? DbParam::make_text(outcome.reason_code)
                 : DbParam::null(),
             DbParam::make_uint64(outcome.moons.size()),
             DbParam::make_text(outcome.inputs_hash),
             outcome.notes.empty() ? DbParam::null()
                                   : DbParam::make_text(outcome.notes)},
            nullptr, error_out)) {
        return false;
    }
    for (const GeneratedMoon& moon : outcome.moons) {
        const std::string designation =
            moons::moon_local_designation(outcome.system_designation,
                                          moon.designation_number);
        std::vector<std::vector<DbValue>> body_rows;
        if (!query(connection,
                   "SELECT body_id FROM celestial_bodies WHERE system_id = ? "
                   "AND local_designation = ?",
                   {DbParam::make_integer(planet.system_id),
                    DbParam::make_text(designation)},
                   body_rows, error_out)) {
            return false;
        }
        if (!body_rows.empty()) {
            error_out = "moon designation already exists without a durable checkpoint";
            return false;
        }
        std::int64_t moon_body_id = 0;
        if (!execute(
                connection,
                "INSERT INTO celestial_bodies "
                "(system_id, type_key, local_designation, display_name, "
                "mass_kg, mass_quality, radius_m, radius_quality) "
                "VALUES (?, 'moon', ?, ?, ?, 'generated', ?, 'generated')",
                {DbParam::make_integer(planet.system_id),
                 DbParam::make_text(designation),
                 DbParam::make_text(moons::moon_display_name(
                     outcome.system_designation, moon.designation_number)),
                 DbParam::make_number(moon.mass_kg),
                 DbParam::make_number(moon.radius_m)},
                &moon_body_id, error_out) ||
            !execute(
                connection,
                "INSERT INTO body_provenance "
                "(body_id, origin, generation_run_id, body_seed, notes) "
                "VALUES (?, 'generated', ?, ?, ?)",
                {DbParam::make_integer(moon_body_id),
                 DbParam::make_integer(generation_run_id),
                 DbParam::make_uint64(moon.moon_seed),
                 DbParam::make_text("K1007-014B generated moon; parent-relative "
                                    "K1007-013 moon engine")},
                nullptr, error_out)) {
            return false;
        }
        std::int64_t orbit_id = 0;
        if (!execute(
                connection,
                "INSERT INTO orbits "
                "(body_id, parent_body_id, semi_major_axis_m, eccentricity, "
                "inclination_deg, lon_asc_node_deg, arg_periapsis_deg, "
                "mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2, "
                "mu_source, orbit_provenance) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'generated', 'generated')",
                {DbParam::make_integer(moon_body_id),
                 DbParam::make_integer(planet.body_id),
                 DbParam::make_number(moon.semi_major_axis_m),
                 DbParam::make_number(moon.eccentricity),
                 DbParam::make_number(moon.inclination_deg),
                 DbParam::make_number(moon.lon_asc_node_deg),
                 DbParam::make_number(moon.arg_periapsis_deg),
                 DbParam::make_number(moon.mean_anomaly_at_epoch_deg),
                 DbParam::make_integer(moon.epoch_game_us),
                 DbParam::make_number(moon.mu_m3_s2)},
                &orbit_id, error_out)) {
            return false;
        }
        const std::string inputs = std::format(
            "{{\"planet\":\"{}\",\"moon_seed\":{},\"moon_hash\":\"{}\","
            "\"semi_major_axis_m\":{},\"eccentricity\":{},\"mu_m3_s2\":{}}}",
            planet.designation, moon.moon_seed, moon.canonical_hash,
            moon.semi_major_axis_m, moon.eccentricity, moon.mu_m3_s2);
        const std::string formula = "k1007_013_moon_engine_v1";
        const std::array<std::pair<std::string_view, std::string>, 8> elements{{
            {"semi_major_axis_m", std::format("{}", moon.semi_major_axis_m)},
            {"eccentricity", std::format("{}", moon.eccentricity)},
            {"inclination_deg", std::format("{}", moon.inclination_deg)},
            {"lon_asc_node_deg", std::format("{}", moon.lon_asc_node_deg)},
            {"arg_periapsis_deg", std::format("{}", moon.arg_periapsis_deg)},
            {"mean_anomaly_at_epoch_deg",
             std::format("{}", moon.mean_anomaly_at_epoch_deg)},
            {"epoch_game_us", std::to_string(moon.epoch_game_us)},
            {"mu_m3_s2", std::format("{}", moon.mu_m3_s2)},
        }};
        for (const auto& [key, value] : elements) {
            const std::string provenance = std::format(
                "element={}\nvalue={}\nformula={}\ninputs={}\n", key, value,
                formula, inputs);
            if (!execute(
                    connection,
                    "INSERT INTO synthetic_orbit_element_provenance "
                    "(orbit_id, element_key, formula_id, reference_frame, "
                    "assumption_note, inputs_json, canonical_hash) "
                    "VALUES (?, ?, ?, 'planet_relative', ?, ?, ?)",
                    {DbParam::make_integer(orbit_id),
                     DbParam::make_text(std::string(key)),
                     DbParam::make_text(formula),
                     DbParam::make_text(
                         "K1007-013 validated parent-relative two-body orbit"),
                     DbParam::make_text(inputs),
                     DbParam::make_text(catalog::Sha256::hex_of(provenance))},
                    nullptr, error_out)) {
                return false;
            }
        }
        if (!execute(
                connection,
                "INSERT INTO moon_population_entries "
                "(body_id, generation_run_id, parent_body_id, moon_seed, "
                "policy_version, config_identity, canonical_hash) "
                "VALUES (?, ?, ?, ?, ?, ?, ?)",
                {DbParam::make_integer(moon_body_id),
                 DbParam::make_integer(generation_run_id),
                 DbParam::make_integer(planet.body_id),
                 DbParam::make_uint64(moon.moon_seed),
                 DbParam::make_text(config.policy_version),
                 DbParam::make_text(config.config_identity()),
                 DbParam::make_text(moon.canonical_hash)},
                nullptr, error_out)) {
            return false;
        }
        std::vector<DbValue> entry_row;
        if (!query_one(
                connection,
                "SELECT entry_id FROM moon_population_entries "
                "WHERE generation_run_id = ? AND moon_seed = ?",
                {DbParam::make_integer(generation_run_id),
                 DbParam::make_uint64(moon.moon_seed)},
                entry_row, error_out) ||
            entry_row.size() != 1 || !integer(entry_row[0])) {
            if (error_out.empty())
                error_out = "new moon entry could not be resolved";
            return false;
        }
        for (const std::string& warning : moon.warnings) {
            if (!insert_moon_warning(connection, *integer(entry_row[0]),
                                     warning, error_out)) {
                return false;
            }
        }
        ++moons_created;
        ++orbits_created;
    }
    return true;
}

std::string moon_run_parameters(const MoonApplyRequest& request,
                                std::string_view config_identity,
                                std::string_view population_identity) {
    return std::format(
        "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\","
        "\"population_config_identity\":\"{}\",\"seed\":{}}}",
        config_identity, request.policy.policy_version, population_identity,
        request.policy.seed);
}

bool create_or_resolve_moon_run(
    catalog::ICatalogConnection& connection, const MoonApplyRequest& request,
    const PopulationRun& population_run, std::string_view config_identity,
    std::uint64_t target, std::int64_t& moon_run_id,
    std::int64_t& generation_run_id, std::string& error_out) {
    const std::string parameters = moon_run_parameters(
        request, config_identity, population_run.config_identity);
    std::vector<std::vector<DbValue>> rows;
    if (!query(connection,
               "SELECT run_id, parameters FROM generation_runs "
               "WHERE generator_key = ? AND generator_version = ? AND seed = ?",
               {DbParam::make_text(request.policy.generator_key),
                DbParam::make_text(request.policy.algorithm_version),
                DbParam::make_uint64(request.policy.seed)},
               rows, error_out)) {
        return false;
    }
    if (!rows.empty()) {
        if (rows.size() != 1 || rows[0].size() != 2 ||
            !integer(rows[0][0]) || !text(rows[0][1]) ||
            *text(rows[0][1]) != parameters) {
            error_out = "generated-moon generation identity conflicts";
            return false;
        }
        generation_run_id = *integer(rows[0][0]);
    } else if (!execute(
                   connection,
                   "INSERT INTO generation_runs "
                   "(generator_key, generator_version, seed, parameters, status) "
                   "VALUES (?, ?, ?, ?, 'running')",
                   {DbParam::make_text(request.policy.generator_key),
                    DbParam::make_text(request.policy.algorithm_version),
                    DbParam::make_uint64(request.policy.seed),
                    DbParam::make_text(parameters)},
                   &generation_run_id, error_out)) {
        return false;
    }
    return execute(
        connection,
        "INSERT INTO synthetic_moon_population_runs "
        "(population_run_id, generation_run_id, generator_key, "
        "generator_version, policy_version, seed, config_identity, "
        "requested_target, completed_through, status) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, 101, 'running')",
        {DbParam::make_integer(population_run.id),
         DbParam::make_integer(generation_run_id),
         DbParam::make_text(request.policy.generator_key),
         DbParam::make_text(request.policy.algorithm_version),
         DbParam::make_text(request.policy.policy_version),
         DbParam::make_uint64(request.policy.seed),
         DbParam::make_text(std::string(config_identity)),
         DbParam::make_uint64(target)},
        &moon_run_id, error_out);
}

bool persist_batch(catalog::ICatalogConnection& connection,
                  const MoonApplyRequest& request,
                  const PopulationRun& population_run,
                  std::int64_t moon_run_id,
                  std::int64_t generation_run_id,
                  std::uint64_t first, std::uint64_t last,
                  std::uint64_t target, const BatchData& batch,
                  std::size_t& moons_created, std::size_t& orbits_created,
                  std::string& error_out) {
    std::map<std::string, std::size_t> planet_index;
    for (std::size_t i = 0; i < batch.planets.size(); ++i) {
        planet_index.emplace(batch.planets[i].input.system_designation + "/" +
                                 batch.planets[i].designation,
                             i);
    }
    for (const PlanetMoonOutcome& outcome : batch.generated.outcomes) {
        const auto it = planet_index.find(outcome.system_designation + "/" +
                                          outcome.planet_designation);
        if (it == planet_index.end() ||
            !persist_outcome(connection, generation_run_id,
                            batch.planets[it->second], outcome,
                            request.policy, moons_created, orbits_created,
                            error_out)) {
            if (error_out.empty())
                error_out = "could not resolve generated moon outcome parent";
            return false;
        }
    }
    for (std::size_t i = 0; i < batch.systems.size(); ++i) {
        const SystemData& system = batch.systems[i];
        const std::size_t outcomes = system.outcome_indices.size();
        const std::size_t generated = [&] {
            std::size_t total = 0;
            for (const auto outcome_i : system.outcome_indices)
                total += batch.generated.outcomes[outcome_i].moons.size();
            return total;
        }();
        const std::size_t zero_or_skipped = [&] {
            std::size_t total = 0;
            for (const auto outcome_i : system.outcome_indices) {
                if (batch.generated.outcomes[outcome_i].decision !=
                    MoonOutcomeDecision::MoonsGenerated)
                    ++total;
            }
            return total;
        }();
        if (!execute(
                connection,
                "INSERT INTO synthetic_moon_system_populations "
                "(moon_population_run_id, population_run_id, "
                "system_population_id, system_ordinal, planet_count, "
                "outcomes_written, generated_moon_count, "
                "zero_or_skipped_count, canonical_hash) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)",
                {DbParam::make_integer(moon_run_id),
                 DbParam::make_integer(population_run.id),
                 DbParam::make_integer(system.system_population_id),
                 DbParam::make_uint64(system.ordinal),
                 DbParam::make_uint64(system.planet_count),
                 DbParam::make_uint64(outcomes),
                 DbParam::make_uint64(generated),
                 DbParam::make_uint64(zero_or_skipped),
                 DbParam::make_text(batch.system_hashes[i])},
                nullptr, error_out)) {
            return false;
        }
    }
    if (!execute(
            connection,
            "INSERT INTO synthetic_moon_population_batches "
            "(moon_population_run_id, first_ordinal, last_ordinal, "
            "system_count, planet_count, generated_moon_count, "
            "zero_or_skipped_count, canonical_hash) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?)",
            {DbParam::make_integer(moon_run_id),
             DbParam::make_uint64(first), DbParam::make_uint64(last),
             DbParam::make_uint64(batch.systems.size()),
             DbParam::make_uint64(batch.planets.size()),
             DbParam::make_uint64(batch.moon_count),
             DbParam::make_uint64(batch.zero_or_skipped),
             DbParam::make_text(batch.hash)},
            nullptr, error_out)) {
        return false;
    }
    const std::string status = last == target ? "completed" : "running";
    if (!execute(
            connection,
            "UPDATE synthetic_moon_population_runs SET "
            "completed_through = ?, requested_target = ?, status = ? "
            "WHERE moon_population_run_id = ? AND completed_through = ?",
            {DbParam::make_uint64(last), DbParam::make_uint64(target),
             DbParam::make_text(status), DbParam::make_integer(moon_run_id),
             DbParam::make_uint64(first - 1)},
            nullptr, error_out) ||
        !execute(
            connection,
            "UPDATE generation_runs SET status = ?, completed_at = "
            "IF(? = 'completed', CURRENT_TIMESTAMP(6), NULL) WHERE run_id = ?",
            {DbParam::make_text(status), DbParam::make_text(status),
             DbParam::make_integer(generation_run_id)},
            nullptr, error_out)) {
        return false;
    }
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

bool verify_completed_moons(catalog::ICatalogConnection& connection,
                            const MoonRun& run,
                            const MoonApplyRequest& request,
                            const PopulationRun& population_run,
                            const moons::MoonConstants& constants,
                            std::string& error_out) {
    std::uint64_t next = 102;
    while (next <= run.through) {
        std::vector<DbValue> row;
        if (!query_one(
                connection,
                "SELECT first_ordinal, last_ordinal, system_count, "
                "canonical_hash FROM synthetic_moon_population_batches "
                "WHERE moon_population_run_id = ? AND first_ordinal = ?",
                {DbParam::make_integer(run.id), DbParam::make_uint64(next)},
                row, error_out) ||
            row.size() != 4 || !integer(row[0]) || !integer(row[1]) ||
            !integer(row[2]) || !text(row[3])) {
            if (error_out.empty())
                error_out = "generated-moon batch ledger has a gap";
            return false;
        }
        const auto first = static_cast<std::uint64_t>(*integer(row[0]));
        const auto last = static_cast<std::uint64_t>(*integer(row[1]));
        if (first != next || last < first || last > run.through ||
            *integer(row[2]) != static_cast<std::int64_t>(last - first + 1)) {
            error_out = "generated-moon batch range conflicts with checkpoint";
            return false;
        }
        BatchData expected;
        if (!load_moon_batch(connection, request, population_run, constants,
                             first, last, run.config_identity, expected,
                             error_out)) {
            return false;
        }
        if (expected.hash != *text(row[3])) {
            error_out = "generated-moon batch hash does not recompute";
            return false;
        }
        std::vector<DbValue> count;
        if (!query_one(
                connection,
                "SELECT COUNT(*) FROM synthetic_moon_system_populations "
                "WHERE moon_population_run_id = ? AND system_ordinal "
                "BETWEEN ? AND ?",
                {DbParam::make_integer(run.id), DbParam::make_uint64(first),
                 DbParam::make_uint64(last)},
                count, error_out) ||
            count.size() != 1 || !integer(count[0]) ||
            *integer(count[0]) != static_cast<std::int64_t>(last - first + 1)) {
            if (error_out.empty())
                error_out = "generated-moon system ledger is incomplete";
            return false;
        }
        std::vector<std::vector<DbValue>> system_rows;
        if (!query(
                connection,
                "SELECT system_ordinal, canonical_hash "
                "FROM synthetic_moon_system_populations "
                "WHERE moon_population_run_id = ? AND system_ordinal "
                "BETWEEN ? AND ? ORDER BY system_ordinal",
                {DbParam::make_integer(run.id), DbParam::make_uint64(first),
                 DbParam::make_uint64(last)},
                system_rows, error_out)) {
            return false;
        }
        if (system_rows.size() != expected.systems.size()) {
            error_out = "generated-moon system rows are missing or duplicated";
            return false;
        }
        for (std::size_t i = 0; i < system_rows.size(); ++i) {
            if (system_rows[i].size() != 2 || !integer(system_rows[i][0]) ||
                !text(system_rows[i][1]) ||
                static_cast<std::uint64_t>(*integer(system_rows[i][0])) !=
                    expected.systems[i].ordinal ||
                *text(system_rows[i][1]) != expected.system_hashes[i]) {
                error_out = "generated-moon canonical system hash conflicts";
                return false;
            }
        }
        std::vector<DbValue> outcome_count;
        if (!query_one(
                connection,
                "SELECT COUNT(*) FROM moon_population_outcomes o "
                "JOIN celestial_bodies p ON p.body_id = o.parent_body_id "
                "JOIN synthetic_system_populations sp "
                "ON sp.system_id = p.system_id "
                "WHERE o.generation_run_id = ? AND sp.population_run_id = ? "
                "AND sp.system_ordinal BETWEEN ? AND ?",
                {DbParam::make_integer(run.generation_run_id),
                 DbParam::make_integer(population_run.id),
                 DbParam::make_uint64(first), DbParam::make_uint64(last)},
                outcome_count, error_out) ||
            outcome_count.size() != 1 || !integer(outcome_count[0]) ||
            *integer(outcome_count[0]) !=
                static_cast<std::int64_t>(expected.planets.size())) {
            if (error_out.empty())
                error_out = "generated-moon planet outcomes are incomplete";
            return false;
        }
        std::vector<DbValue> moon_count;
        if (!query_one(
                connection,
                "SELECT COUNT(*) FROM moon_population_entries e "
                "JOIN celestial_bodies p ON p.body_id = e.parent_body_id "
                "JOIN synthetic_system_populations sp "
                "ON sp.system_id = p.system_id "
                "WHERE e.generation_run_id = ? AND sp.population_run_id = ? "
                "AND sp.system_ordinal BETWEEN ? AND ?",
                {DbParam::make_integer(run.generation_run_id),
                 DbParam::make_integer(population_run.id),
                 DbParam::make_uint64(first), DbParam::make_uint64(last)},
                moon_count, error_out) ||
            moon_count.size() != 1 || !integer(moon_count[0]) ||
            *integer(moon_count[0]) !=
                static_cast<std::int64_t>(expected.moon_count)) {
            if (error_out.empty())
                error_out = "generated-moon entries conflict with canonical batch";
            return false;
        }
        next = last + 1;
    }
    if (next != run.through + 1) {
        error_out = "generated-moon batches do not reach durable checkpoint";
        return false;
    }
    return true;
}

} // namespace

MoonApplyReport apply_generated_moons(catalog::ICatalogConnection& connection,
                                     const MoonApplyRequest& request) {
    MoonApplyReport report;
    std::string error;
    if (!request.policy.validate(error)) {
        report.error = error;
        return report;
    }
    const auto valid_token = [](std::string_view value) {
        return !value.empty() &&
               std::all_of(value.begin(), value.end(), [](unsigned char ch) {
                   return (ch >= 'a' && ch <= 'z') ||
                          (ch >= 'A' && ch <= 'Z') ||
                          (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' ||
                          ch == '-';
               });
    };
    if (request.policy.generator_key != "synthetic-moon-populate" ||
        request.policy.algorithm_version != "1.0.0" ||
        !valid_token(request.policy.policy_version)) {
        report.error =
            "generated-moon generator key/version or policy token is invalid";
        return report;
    }
    if (request.batch_size == 0 || request.batch_size > 4096 ||
        request.target_system_count > 1'000'000) {
        report.error = "moon target or batch size is outside its allowed range";
        return report;
    }
    PopulationRun population_run;
    moons::MoonConstants constants;
    std::uint64_t target = 0;
    if (!load_constants_and_context(connection, request, population_run,
                                    constants, target, report.error)) {
        return report;
    }
    report.config_identity = request.policy.config_identity();
    MoonRun moon_run;
    bool found_run = false;
    if (!load_moon_run(connection, population_run, request.policy, moon_run,
                       found_run, report.error)) {
        return report;
    }
    report.completed_through = found_run ? moon_run.through : 101;
    report.requested_target = target;
    report.preview_only = !request.apply_authorized;
    if ((found_run && target < moon_run.target) ||
        target < report.completed_through) {
        report.error = "generated-moon target cannot shrink an existing run";
        return report;
    }
    if (found_run && report.completed_through > 101 &&
        !verify_completed_moons(connection, moon_run, request, population_run,
                                constants, report.error)) {
        return report;
    }
    if (report.completed_through >= target) {
        report.idempotent = true;
        report.committed = request.apply_authorized;
        return report;
    }

    report.first_ordinal = report.completed_through + 1;
    report.last_ordinal = std::min<std::uint64_t>(
        target, report.completed_through + request.batch_size);
    BatchData batch;
    if (!load_moon_batch(connection, request, population_run, constants,
                         report.first_ordinal, report.last_ordinal,
                         report.config_identity, batch, report.error)) {
        return report;
    }
    report.systems_evaluated = batch.systems.size();
    report.planets_evaluated = batch.planets.size();
    report.outcomes_zero_or_skipped = batch.zero_or_skipped;
    report.moons_created = batch.moon_count;
    report.orbits_created = batch.moon_count;
    report.batch_hash = batch.hash;
    if (!request.apply_authorized) return report;
    if (request.approved_batch_hash.empty() ||
        request.approved_batch_hash != report.batch_hash) {
        report.error = "approved moon batch hash is absent or does not match preview";
        return report;
    }
    report.moons_created = 0;
    report.orbits_created = 0;

    if (!connection.begin(report.error)) return report;
    auto fail = [&](std::string reason) {
        rollback(connection, report.error, std::move(reason));
        return report;
    };
    std::vector<DbValue> locked_population;
    if (!query_one(
            connection,
            "SELECT completed_through, config_identity FROM "
            "synthetic_population_runs WHERE population_run_id = ? FOR UPDATE",
            {DbParam::make_integer(population_run.id)}, locked_population,
            report.error) ||
        locked_population.size() != 2 || !integer(locked_population[0]) ||
        !text(locked_population[1]) ||
        static_cast<std::uint64_t>(*integer(locked_population[0])) !=
            population_run.through ||
        *text(locked_population[1]) != population_run.config_identity ||
        population_run.through < target) {
        return fail("V2 population changed after generated-moon preview");
    }

    std::int64_t moon_run_id = 0;
    std::int64_t generation_run_id = 0;
    if (found_run) {
        std::vector<DbValue> locked_run;
        if (!query_one(
                connection,
                "SELECT moon_population_run_id, generation_run_id, "
                "completed_through, config_identity FROM "
                "synthetic_moon_population_runs "
                "WHERE moon_population_run_id = ? FOR UPDATE",
                {DbParam::make_integer(moon_run.id)}, locked_run,
                report.error) ||
            locked_run.size() != 4 || !integer(locked_run[0]) ||
            !integer(locked_run[1]) || !integer(locked_run[2]) ||
            !text(locked_run[3]) ||
            static_cast<std::uint64_t>(*integer(locked_run[2])) !=
                moon_run.through ||
            *text(locked_run[3]) != report.config_identity) {
            return fail("generated-moon checkpoint changed after preview");
        }
        moon_run_id = *integer(locked_run[0]);
        generation_run_id = *integer(locked_run[1]);
        if (!execute(
                connection,
                "UPDATE synthetic_moon_population_runs SET requested_target = ? "
                "WHERE moon_population_run_id = ? AND requested_target <= ?",
                {DbParam::make_uint64(target), DbParam::make_integer(moon_run_id),
                 DbParam::make_uint64(target)},
                nullptr, report.error)) {
            return fail("failed to advance generated-moon target");
        }
    } else {
        std::vector<std::vector<DbValue>> existing;
        if (!query(connection,
                   "SELECT moon_population_run_id FROM "
                   "synthetic_moon_population_runs WHERE population_run_id = ? "
                   "FOR UPDATE",
                   {DbParam::make_integer(population_run.id)}, existing,
                   report.error)) {
            return fail("failed to recheck generated-moon run uniqueness");
        }
        if (!existing.empty()) {
            return fail("generated-moon run appeared after preview");
        }
        if (!create_or_resolve_moon_run(
                connection, request, population_run, report.config_identity,
                target, moon_run_id, generation_run_id, report.error)) {
            return fail("could not create generated-moon run: " + report.error);
        }
    }
    if (!persist_batch(connection, request, population_run, moon_run_id,
                       generation_run_id, report.first_ordinal,
                       report.last_ordinal, target, batch, report.moons_created,
                       report.orbits_created, report.error)) {
        return fail("generated-moon batch failed: " + report.error);
    }
    if (!connection.commit(report.error)) {
        const std::string commit_error = report.error;
        std::vector<DbValue> durable;
        std::string reconcile_error;
        const bool reconciled =
            query_one(
                connection,
                "SELECT canonical_hash, completed_through "
                "FROM synthetic_moon_population_batches b "
                "JOIN synthetic_moon_population_runs r "
                "ON r.moon_population_run_id = b.moon_population_run_id "
                "WHERE b.moon_population_run_id = ? AND first_ordinal = ?",
                {DbParam::make_integer(moon_run_id),
                 DbParam::make_uint64(report.first_ordinal)},
                durable, reconcile_error) &&
            durable.size() == 2 && text(durable[0]) &&
            *text(durable[0]) == report.batch_hash && integer(durable[1]) &&
            static_cast<std::uint64_t>(*integer(durable[1])) >=
                report.last_ordinal;
        if (!reconciled) {
            report.error =
                "generated-moon commit outcome is unknown; no replay was attempted: " +
                commit_error +
                (reconcile_error.empty()
                     ? std::string{}
                     : " (reconcile failed: " + reconcile_error + ")");
            return report;
        }
    }
    report.committed = true;
    report.preview_only = false;
    report.completed_through = report.last_ordinal;
    return report;
}

} // namespace kepler::universe_generation::population
