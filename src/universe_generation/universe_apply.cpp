#include "universe_generation/universe_apply.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <vector>

namespace kepler::universe_generation {
namespace {

using catalog::DbParam;
using catalog::DbValue;

std::optional<std::int64_t> integer(const DbValue& value) {
    if (value.kind == DbValue::Kind::Integer) return value.integer;
    return std::nullopt;
}
std::optional<std::string> text(const DbValue& value) {
    if (value.kind == DbValue::Kind::Text) return value.text;
    return std::nullopt;
}

bool query_one(catalog::ICatalogConnection& connection, std::string_view sql,
               const std::vector<DbParam>& params,
               std::vector<DbValue>& row_out, std::string& error_out) {
    std::vector<std::vector<DbValue>> rows;
    if (!connection.query(sql, params, rows, error_out)) return false;
    if (rows.size() != 1) {
        error_out = "expected exactly one database row";
        return false;
    }
    row_out = std::move(rows.front());
    return true;
}

bool execute(catalog::ICatalogConnection& connection, std::string_view sql,
             const std::vector<DbParam>& params, std::int64_t* id,
             std::string& error_out) {
    std::int64_t ignored = 0;
    return connection.execute(sql, params, id ? *id : ignored, error_out);
}

bool rollback(catalog::ICatalogConnection& connection, std::string& error_out,
              std::string reason) {
    std::string rollback_error;
    if (!connection.rollback(rollback_error)) {
        error_out = std::move(reason) + "; rollback also failed: " +
                    rollback_error;
    } else {
        error_out = std::move(reason);
    }
    return false;
}

} // namespace

bool apply_expansion(catalog::ICatalogConnection& connection,
                     const Config& config, ApplyReport& report_out,
                     std::string& error_out) {
    ApplyReport report;
    if (!config.validate(error_out)) return false;

    std::vector<DbValue> row;
    if (!query_one(connection, "SELECT COUNT(*) FROM systems", {}, row,
                   error_out) || row.size() != 1 || !integer(row[0])) {
        if (error_out.empty()) error_out = "cannot read current system count";
        return false;
    }
    const auto current_signed = *integer(row[0]);
    if (current_signed < 0) {
        error_out = "database returned a negative system count";
        return false;
    }
    report.initial_count = static_cast<std::uint64_t>(current_signed);
    if (report.initial_count < kDefaultTargetSystemCount) {
        error_out = "universe expansion requires the reconstructed 101-system "
                    "observed baseline";
        return false;
    }
    if (config.target_system_count < report.initial_count) {
        error_out = "target system count is below the existing database count; "
                    "shrink is not supported";
        return false;
    }

    std::vector<std::vector<DbValue>> expansions;
    if (!connection.query(
            "SELECT expansion_id, generator_version, policy_version, seed, "
            "config_identity, baseline_count, completed_through, "
            "requested_target, generation_run_id FROM universe_expansions "
            "WHERE generator_key = ? ORDER BY expansion_id",
            {DbParam::make_text(kGeneratorKey)}, expansions, error_out)) {
        return false;
    }

    std::int64_t expansion_id = 0;
    std::int64_t generation_run_id = 0;
    std::uint64_t completed = kDefaultTargetSystemCount;
    const std::string identity = config.identity();
    if (expansions.empty()) {
        if (report.initial_count != kDefaultTargetSystemCount) {
            error_out = "synthetic systems exist without an expansion ledger; "
                        "refusing unsafe adoption";
            return false;
        }
        if (!connection.begin(error_out)) return false;
        const std::string params = std::format(
            "{{\"config_identity\":\"{}\",\"policy_version\":\"{}\"," 
            "\"baseline_count\":101}}", identity, config.policy_version);
        if (!execute(connection,
                "INSERT INTO generation_runs (generator_key, "
                "generator_version, seed, parameters, status) VALUES "
                "(?, ?, ?, ?, 'running')",
                {DbParam::make_text(kGeneratorKey),
                 DbParam::make_text(kGeneratorVersion),
                 DbParam::make_uint64(config.seed), DbParam::make_text(params)},
                &generation_run_id, error_out)) {
            return rollback(connection, error_out,
                            "failed to create universe generation run: " + error_out);
        }
        if (!execute(connection,
                "INSERT INTO universe_expansions (generator_key, "
                "generator_version, policy_version, seed, config_identity, "
                "baseline_count, completed_through, requested_target, "
                "generation_run_id) VALUES (?, ?, ?, ?, ?, 101, 101, ?, ?)",
                {DbParam::make_text(kGeneratorKey),
                 DbParam::make_text(kGeneratorVersion),
                 DbParam::make_text(config.policy_version),
                 DbParam::make_uint64(config.seed), DbParam::make_text(identity),
                 DbParam::make_uint64(config.target_system_count),
                 DbParam::make_integer(generation_run_id)},
                &expansion_id, error_out)) {
            return rollback(connection, error_out,
                            "failed to create universe expansion ledger: " + error_out);
        }
        if (!connection.commit(error_out)) {
            error_out = "universe expansion setup commit failed; commit outcome "
                        "must be inspected before retry: " + error_out;
            return false;
        }
    } else {
        if (expansions.size() != 1 || expansions[0].size() != 9) {
            error_out = "ambiguous or malformed universe expansion ledger";
            return false;
        }
        const auto& e = expansions[0];
        const auto eid = integer(e[0]);
        const auto version = text(e[1]);
        const auto policy = text(e[2]);
        const auto seed = integer(e[3]);
        const auto stored_identity = text(e[4]);
        const auto baseline = integer(e[5]);
        const auto through = integer(e[6]);
        const auto run_id = integer(e[8]);
        if (!eid || !version || !policy || !seed || !stored_identity ||
            !baseline || !through || !run_id ||
            *version != kGeneratorVersion || *policy != config.policy_version ||
            static_cast<std::uint64_t>(*seed) != config.seed ||
            *stored_identity != identity || *baseline != 101 || *through < 101) {
            error_out = "seed/policy/config mismatch with durable universe "
                        "expansion ledger; refusing unsafe reapply";
            return false;
        }
        expansion_id = *eid;
        generation_run_id = *run_id;
        completed = static_cast<std::uint64_t>(*through);
        if (report.initial_count != completed) {
            error_out = "database system count disagrees with expansion "
                        "checkpoint; refusing resume";
            return false;
        }
        std::int64_t ignored = 0;
        if (!execute(connection,
                "UPDATE universe_expansions SET requested_target = ? WHERE "
                "expansion_id = ? AND requested_target <= ?",
                {DbParam::make_uint64(config.target_system_count),
                 DbParam::make_integer(expansion_id),
                 DbParam::make_uint64(config.target_system_count)},
                &ignored, error_out)) {
            return false;
        }
    }

    while (completed < config.target_system_count) {
        const std::uint64_t first = completed + 1;
        const std::uint64_t last = std::min<std::uint64_t>(
            config.target_system_count,
            completed + static_cast<std::uint64_t>(config.batch_size));
        auto systems = generate_batch(first, last, config);
        report.peak_batch_systems =
            std::max(report.peak_batch_systems, systems.size());
        const std::string hash = batch_hash(systems);
        if (!connection.begin(error_out)) return false;
        for (const auto& system : systems) {
            std::int64_t system_id = 0;
            if (!execute(connection,
                    "INSERT INTO systems (internal_designation, display_name, "
                    "membership_status, is_origin, position_quality) VALUES "
                    "(?, ?, 'selected', 0, 'unknown')",
                    {DbParam::make_text(system.stable_key),
                     DbParam::make_text(system.stable_key)},
                    &system_id, error_out)) {
                return rollback(connection, error_out,
                                "system insert failed at ordinal " +
                                std::to_string(system.ordinal) + ": " + error_out);
            }
            std::int64_t body_id = 0;
            if (!execute(connection,
                    "INSERT INTO celestial_bodies (system_id, type_key, "
                    "local_designation, display_name, mass_kg, mass_quality, "
                    "radius_m, radius_quality, temperature_k, "
                    "temperature_quality) VALUES (?, 'star', ?, ?, ?, "
                    "'generated', ?, 'generated', ?, 'generated')",
                    {DbParam::make_integer(system_id),
                     DbParam::make_text(system.star_designation),
                     DbParam::make_text(system.star_designation),
                     DbParam::make_number(system.star_mass_kg),
                     DbParam::make_number(system.star_radius_m),
                     DbParam::make_number(system.star_temperature_k)},
                    &body_id, error_out) ||
                !execute(connection,
                    "INSERT INTO body_provenance (body_id, origin, "
                    "generation_run_id, body_seed, notes) VALUES (?, "
                    "'generated', ?, ?, 'K1007-014A synthetic system star')",
                    {DbParam::make_integer(body_id),
                     DbParam::make_integer(generation_run_id),
                     DbParam::make_uint64(system.system_seed)},
                    nullptr, error_out) ||
                !execute(connection,
                    "INSERT INTO universe_system_generation (system_id, "
                    "expansion_id, system_ordinal, stable_key, system_seed, "
                    "canonical_hash) VALUES (?, ?, ?, ?, ?, ?)",
                    {DbParam::make_integer(system_id),
                     DbParam::make_integer(expansion_id),
                     DbParam::make_uint64(system.ordinal),
                     DbParam::make_text(system.stable_key),
                     DbParam::make_uint64(system.system_seed),
                     DbParam::make_text(system.canonical_hash)},
                    nullptr, error_out)) {
                return rollback(connection, error_out,
                                "synthetic star/provenance insert failed at "
                                "ordinal " + std::to_string(system.ordinal) +
                                ": " + error_out);
            }
        }
        if (!execute(connection,
                "INSERT INTO universe_expansion_batches (expansion_id, "
                "first_ordinal, last_ordinal, canonical_hash, system_count) "
                "VALUES (?, ?, ?, ?, ?)",
                {DbParam::make_integer(expansion_id),
                 DbParam::make_uint64(first), DbParam::make_uint64(last),
                 DbParam::make_text(hash),
                 DbParam::make_uint64(systems.size())},
                nullptr, error_out) ||
            !execute(connection,
                "UPDATE universe_expansions SET completed_through = ? WHERE "
                "expansion_id = ? AND completed_through = ?",
                {DbParam::make_uint64(last),
                 DbParam::make_integer(expansion_id),
                 DbParam::make_uint64(completed)},
                nullptr, error_out)) {
            return rollback(connection, error_out,
                            "batch checkpoint failed: " + error_out);
        }
        if (!connection.commit(error_out)) {
            error_out = "batch commit failed with unknown durability; inspect "
                        "the ledger before retry: " + error_out;
            return false;
        }
        completed = last;
        ++report.batches_committed;
        report.systems_written += systems.size();
        if (config.fault_after_batches > 0 &&
            report.batches_committed == config.fault_after_batches) {
            error_out = "injected interruption after committed batch; safe "
                        "resume begins at ordinal " +
                        std::to_string(completed + 1);
            return false;
        }
    }

    report.final_count = completed;
    report.idempotent = report.systems_written == 0;
    report_out = report;
    return true;
}

} // namespace kepler::universe_generation
