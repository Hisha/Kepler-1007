#!/usr/bin/env bash
# K1007-011: deterministic scientific-content dump for rebuild comparison
# (REQ-011-008; assignment register R062/R063).
#
# Dumps the SCIENTIFIC content of the local development `kepler1007`
# database in a normalized, sorted, surrogate-free form:
#
#   EXCLUDED (deliberately non-deterministic / structural — R063):
#     - every surrogate AUTO_INCREMENT id (source_id, system_id, body_id,
#       observation_id, run_id, batch_id, entry_id, solution_id,
#       eligibility_id, warning_id) — joins go through natural keys;
#     - wall-clock timestamps (created_at, updated_at, applied_at,
#       completed_at, ingested_at); all mutable asteroid runtime state.
#
#   INCLUDED:
#     - catalog_observations.observed_at (a scientific value carried from
#       the pinned NASA snapshot, not an ingestion timestamp);
#     - content hashes produced by the pipeline itself (canonical_hash,
#       entry_hash, basis_hash, checksum_hex) — deterministic by design.
#
# Output: one line per record, fields joined by '|', NULL as '-', sections
# sorted by natural key; per-section sha256 and a whole-dump sha256.
# Two rebuilds of the same pinned inputs must produce byte-identical dumps.
#
# Usage: tests/live-db-comparison-dump.sh <output-path>
# Exit 0 only when the dump was written completely.

set -uo pipefail
export LC_ALL=C

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

EXPECTED_DB_NAME="kepler1007"
EXPECTED_DB_HOST="127.0.0.1"

OUT="${1:-}"
[ -n "$OUT" ] || { echo "usage: $0 <output-path>" >&2; exit 2; }

[ -f ".local/database.env" ] || { echo "DUMP FAILED: .local/database.env missing" >&2; exit 1; }
set -a
# shellcheck disable=SC1091
. ./.local/database.env
set +a
[ "${KEPLER_DB_NAME:-}" = "$EXPECTED_DB_NAME" ] \
    || { echo "DUMP FAILED: KEPLER_DB_NAME is '${KEPLER_DB_NAME:-<unset>}'; refusing" >&2; exit 1; }
[ "${KEPLER_DB_HOST:-}" = "$EXPECTED_DB_HOST" ] \
    || { echo "DUMP FAILED: KEPLER_DB_HOST is '${KEPLER_DB_HOST:-<unset>}'; local-only" >&2; exit 1; }

db_sql() {
    MYSQL_PWD="$KEPLER_DB_PASSWORD" mariadb \
        --host="$KEPLER_DB_HOST" --port="$KEPLER_DB_PORT" \
        --user="$KEPLER_DB_USER" --ssl-ca="$KEPLER_DB_CA_FILE" \
        --batch --skip-column-names "$@"
}

SERVER_IDENTITY="$(db_sql "$EXPECTED_DB_NAME" -e \
    "SELECT CONCAT('server=', @@version, ' db=', DATABASE());")" \
    || { echo "DUMP FAILED: cannot connect" >&2; exit 1; }

: > "$OUT"

section() {
    # section <name> <sql>
    local name="$1" sql="$2" tmp
    tmp="$(mktemp /tmp/opencode/k1007-dump-XXXXXX)"
    # Fail loudly on a query error: an empty result set is legitimate, but
    # an SQL error must never masquerade as "0 rows" (it silently corrupts
    # the comparison baseline).
    if ! db_sql "$EXPECTED_DB_NAME" -e "$sql" > "$tmp" 2>&1; then
        printf 'DUMP FAILED: section %s query errored:\n' "$name" >&2
        head -3 "$tmp" >&2
        rm -f "$tmp"
        exit 1
    fi
    local n hash
    n="$(wc -l < "$tmp")"
    hash="$(sha256sum "$tmp" | cut -d' ' -f1)"
    {
        printf '## SECTION %s rows=%s sha256=%s\n' "$name" "$n" "$hash"
        cat "$tmp"
    } >> "$OUT"
    rm -f "$tmp"
    printf '  %-28s %6s rows  %s\n' "$name" "$n" "${hash:0:16}…"
}

printf '== kepler1007 scientific-content dump ==\n'
printf 'identity: %s\n' "$SERVER_IDENTITY"
printf 'excluded: surrogate auto_increment ids; created_at/updated_at/applied_at/completed_at/ingested_at\n\n'

# ── structure ────────────────────────────────────────────────────────────────
section schema_migrations "
    SELECT CONCAT_WS('|', version, name, checksum_hex, tool_id)
    FROM schema_migrations ORDER BY version;"

section catalog_sources "
    SELECT CONCAT_WS('|', source_key, display_name, catalog_version, description)
    FROM catalog_sources ORDER BY source_key;"

section generation_runs "
    SELECT CONCAT_WS('|', generator_key, generator_version, seed,
                     IFNULL(parameters, '-'), status)
    FROM generation_runs
    ORDER BY generator_key, generator_version, seed;"

section orbit_apply_batches "
    SELECT CONCAT_WS('|', batch_hash, manifest_hash, state)
    FROM orbit_apply_batches ORDER BY batch_hash;"

# ── catalog content (natural-key joins) ──────────────────────────────────────
section systems "
    SELECT CONCAT_WS('|', s.internal_designation, s.display_name,
                     s.membership_status, s.is_origin, s.origin_unique,
                     s.position_frame, s.position_x_m, s.position_y_m,
                     s.position_z_m, s.position_quality)
    FROM systems s ORDER BY s.internal_designation;"

section celestial_bodies "
    SELECT CONCAT_WS('|', s.internal_designation, b.local_designation,
                     b.type_key, b.display_name, b.mass_kg, b.mass_quality,
                     b.radius_m, b.radius_quality, b.luminosity_w,
                     b.luminosity_quality, b.temperature_k,
                     b.temperature_quality, b.spectral_class)
    FROM celestial_bodies b JOIN systems s ON s.system_id = b.system_id
    ORDER BY s.internal_designation, b.local_designation;"

section catalog_observations "
    SELECT CONCAT_WS('|', s.internal_designation, b.local_designation,
                     cs.source_key, o.external_object_id, o.property_key,
                     o.value_status, o.value_double, o.value_text, o.unit,
                     o.uncertainty_double, o.uncertainty_kind, o.observed_at,
                     o.quality, o.ingest_batch)
    FROM catalog_observations o
    JOIN catalog_sources cs ON cs.source_id = o.source_id
    LEFT JOIN celestial_bodies b ON b.body_id = o.subject_body_id
    LEFT JOIN systems s ON s.system_id = COALESCE(b.system_id, o.subject_system_id)
    ORDER BY s.internal_designation, b.local_designation, o.property_key,
             o.external_object_id, o.observed_at;"

section body_provenance "
    SELECT CONCAT_WS('|', s.internal_designation, b.local_designation,
                     bp.origin, cs.source_key, bp.external_object_id,
                     gr.generator_key, gr.generator_version, gr.seed, bp.body_seed)
    FROM body_provenance bp
    JOIN celestial_bodies b ON b.body_id = bp.body_id
    JOIN systems s ON s.system_id = b.system_id
    LEFT JOIN catalog_sources cs ON cs.source_id = bp.source_id
    LEFT JOIN generation_runs gr ON gr.run_id = bp.generation_run_id
    ORDER BY s.internal_designation, b.local_designation, bp.origin;"

section universe_expansions "
    SELECT CONCAT_WS('|', generator_key, generator_version, policy_version,
                     seed, config_identity, baseline_count,
                     completed_through, requested_target)
    FROM universe_expansions ORDER BY generator_key, generator_version,
                                      policy_version, seed;"

section universe_system_generation "
    SELECT CONCAT_WS('|', u.system_ordinal, u.stable_key, u.system_seed,
                     u.canonical_hash, e.config_identity)
    FROM universe_system_generation u
    JOIN universe_expansions e ON e.expansion_id = u.expansion_id
    ORDER BY u.system_ordinal;"

section synthetic_population_runs "
    SELECT CONCAT_WS('|', e.config_identity, r.generator_key,
                     r.generator_version, r.policy_version, r.seed,
                     r.config_identity, r.baseline_count, r.requested_target,
                     r.completed_through, r.status)
    FROM synthetic_population_runs r
    JOIN universe_expansions e ON e.expansion_id = r.expansion_id
    ORDER BY r.generator_key, r.generator_version, r.policy_version, r.seed;"

section synthetic_population_batches "
    SELECT CONCAT_WS('|', r.config_identity, b.first_ordinal,
                     b.last_ordinal, b.system_count, b.canonical_hash)
    FROM synthetic_population_batches b
    JOIN synthetic_population_runs r
      ON r.population_run_id = b.population_run_id
    ORDER BY r.config_identity, b.first_ordinal;"

section synthetic_system_populations "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     p.system_ordinal, p.stable_key, p.system_seed,
                     p.v1_canonical_hash, p.architecture,
                     p.requested_planet_count, p.planet_count, p.star_count,
                     p.outcome_code, p.canonical_hash)
    FROM synthetic_system_populations p
    JOIN synthetic_population_runs r
      ON r.population_run_id = p.population_run_id
    JOIN systems s ON s.system_id = p.system_id
    ORDER BY r.config_identity, p.system_ordinal;"

section synthetic_body_metadata "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     m.stable_body_key, m.body_seed, m.body_role,
                     m.confidence_tier, m.planet_class, m.model_label,
                     m.luminosity_proxy_w, m.spectral_class_proxy,
                     m.temperature_proxy_k, m.assumed_density_kg_m3,
                     m.equilibrium_temperature_proxy_k,
                     m.source_input_hash, m.canonical_hash)
    FROM synthetic_body_metadata m
    JOIN synthetic_population_runs r
      ON r.population_run_id = m.population_run_id
    JOIN celestial_bodies b ON b.body_id = m.body_id
    JOIN systems s ON s.system_id = b.system_id
    ORDER BY r.config_identity, s.internal_designation, m.stable_body_key;"

section synthetic_orbit_decisions "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     d.stable_body_key, d.parent_stable_key, d.decision,
                     d.reason_code, d.canonical_hash)
    FROM synthetic_orbit_decisions d
    JOIN synthetic_population_runs r
      ON r.population_run_id = d.population_run_id
    JOIN synthetic_system_populations p
      ON p.system_population_id = d.system_population_id
    JOIN systems s ON s.system_id = p.system_id
    ORDER BY r.config_identity, s.internal_designation, d.stable_body_key;"

section synthetic_orbit_element_provenance "
    SELECT CONCAT_WS('|', s.internal_designation, b.local_designation,
                     p.element_key, p.formula_id, p.reference_frame,
                     p.assumption_note, p.inputs_json, p.canonical_hash)
    FROM synthetic_orbit_element_provenance p
    JOIN orbits o ON o.orbit_id = p.orbit_id
    JOIN celestial_bodies b ON b.body_id = o.body_id
    JOIN systems s ON s.system_id = b.system_id
    ORDER BY s.internal_designation, b.local_designation, p.element_key;"

section synthetic_population_warnings "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     IFNULL(w.stable_body_key, '-'), w.warning_code,
                     IFNULL(w.warning_context, '-'))
    FROM synthetic_population_warnings w
    JOIN synthetic_population_runs r
      ON r.population_run_id = w.population_run_id
    JOIN synthetic_system_populations p
      ON p.system_population_id = w.system_population_id
    JOIN systems s ON s.system_id = p.system_id
    ORDER BY r.config_identity, s.internal_designation,
             w.stable_body_key, w.warning_code;"

section synthetic_moon_population_runs "
    SELECT CONCAT_WS('|', p.config_identity, r.generator_key,
                     r.generator_version, r.policy_version, r.seed,
                     r.config_identity, r.requested_target, r.completed_through,
                     r.status)
    FROM synthetic_moon_population_runs r
    JOIN synthetic_population_runs p
      ON p.population_run_id = r.population_run_id
    ORDER BY p.config_identity, r.generator_key, r.generator_version,
             r.policy_version, r.seed;"

section synthetic_moon_population_batches "
    SELECT CONCAT_WS('|', p.config_identity, b.first_ordinal,
                     b.last_ordinal, b.system_count, b.planet_count,
                     b.generated_moon_count, b.zero_or_skipped_count,
                     b.canonical_hash)
    FROM synthetic_moon_population_batches b
    JOIN synthetic_moon_population_runs r
      ON r.moon_population_run_id = b.moon_population_run_id
    JOIN synthetic_population_runs p
      ON p.population_run_id = r.population_run_id
    ORDER BY p.config_identity, b.first_ordinal;"

section synthetic_moon_system_populations "
    SELECT CONCAT_WS('|', p.config_identity, s.internal_designation,
                     m.system_ordinal, m.planet_count, m.outcomes_written,
                     m.generated_moon_count, m.zero_or_skipped_count,
                     m.canonical_hash)
    FROM synthetic_moon_system_populations m
    JOIN synthetic_moon_population_runs r
      ON r.moon_population_run_id = m.moon_population_run_id
    JOIN synthetic_population_runs p
      ON p.population_run_id = r.population_run_id
    JOIN synthetic_system_populations sp
      ON sp.system_population_id = m.system_population_id
    JOIN systems s ON s.system_id = sp.system_id
    ORDER BY p.config_identity, m.system_ordinal;"

section generated_moon_outcomes "
    SELECT CONCAT_WS('|', gr.generator_key, gr.generator_version, gr.seed,
                     s.internal_designation, b.local_designation,
                     o.decision, o.reason_code, o.moon_count,
                     o.inputs_hash, IFNULL(o.notes, '-'))
    FROM moon_population_outcomes o
    JOIN generation_runs gr ON gr.run_id = o.generation_run_id
    JOIN celestial_bodies b ON b.body_id = o.parent_body_id
    JOIN systems s ON s.system_id = b.system_id
    WHERE gr.generator_key = 'synthetic-moon-populate'
    ORDER BY gr.generator_key, gr.generator_version, gr.seed,
             s.internal_designation, b.local_designation;"

section generated_moon_entries "
    SELECT CONCAT_WS('|', gr.generator_key, gr.generator_version, gr.seed,
                     s.internal_designation, p.local_designation,
                     m.local_designation, e.moon_seed, e.policy_version,
                     e.config_identity, e.canonical_hash)
    FROM moon_population_entries e
    JOIN generation_runs gr ON gr.run_id = e.generation_run_id
    JOIN celestial_bodies m ON m.body_id = e.body_id
    JOIN celestial_bodies p ON p.body_id = e.parent_body_id
    JOIN systems s ON s.system_id = p.system_id
    WHERE gr.generator_key = 'synthetic-moon-populate'
    ORDER BY gr.generator_key, gr.generator_version, gr.seed,
             s.internal_designation, p.local_designation, e.moon_seed;"

section generated_moon_warnings "
    SELECT CONCAT_WS('|', gr.generator_key, gr.generator_version, gr.seed,
                     s.internal_designation, p.local_designation,
                     m.local_designation, w.warning_code, w.severity,
                     IFNULL(w.inputs_summary, '-'),
                     IFNULL(w.diagnostics_json, '-'))
    FROM moon_population_warnings w
    JOIN moon_population_entries e ON e.entry_id = w.entry_id
    JOIN generation_runs gr ON gr.run_id = e.generation_run_id
    JOIN celestial_bodies m ON m.body_id = e.body_id
    JOIN celestial_bodies p ON p.body_id = e.parent_body_id
    JOIN systems s ON s.system_id = p.system_id
    WHERE gr.generator_key = 'synthetic-moon-populate'
    ORDER BY gr.generator_key, gr.generator_version, gr.seed,
             s.internal_designation, p.local_designation, m.local_designation,
             w.warning_code;"

section catalog_eligibility "
    SELECT CONCAT_WS('|', gr.generator_key, gr.generator_version, gr.seed,
                     e.hostname, s.internal_designation, e.decision,
                     e.reason_code, e.reason_detail, e.basis_hash,
                     e.policy_version)
    FROM catalog_eligibility e
    JOIN generation_runs gr ON gr.run_id = e.generation_run_id
    LEFT JOIN systems s ON s.system_id = e.system_id
    ORDER BY gr.generator_key, gr.generator_version, gr.seed, e.hostname;"

# ── apply/persistence content (natural-key joins) ────────────────────────────
section orbit_solutions "
    SELECT CONCAT_WS('|', gr.generator_key, gr.generator_version, gr.seed,
                     IFNULL(s.internal_designation, '-'), cs.source_key,
                     sol.subject_key,
                     sol.solution_key, sol.coherence_status, sol.selected_rung,
                     sol.semi_major_axis_m, sol.eccentricity,
                     sol.inclination_deg, sol.lon_asc_node_deg,
                     sol.arg_periapsis_deg, sol.mean_anomaly_at_epoch_deg,
                     sol.epoch_game_us, sol.mu_m3_s2, sol.mu_source,
                     IFNULL((SELECT CONCAT_WS('/', co.external_object_id,
                                               co.property_key)
                             FROM catalog_observations co
                             WHERE co.observation_id = sol.dominant_observation_id),
                            '-'),
                     IFNULL((SELECT sup.subject_key FROM orbit_solutions sup
                             WHERE sup.solution_id = sol.supersedes_solution_id),
                            '-'),
                     IFNULL((SELECT CONCAT_WS('/', s2.internal_designation,
                                              b2.local_designation)
                             FROM celestial_bodies b2
                             JOIN systems s2 ON s2.system_id = b2.system_id
                             WHERE b2.body_id = sol.applied_body_id),
                            '-'),
                     sol.canonical_hash, sol.lifecycle_status)
    FROM orbit_solutions sol
    JOIN generation_runs gr ON gr.run_id = sol.generation_run_id
    -- system_id is NULL for persisted drafts (linkage via subject_key until
    -- activation); LEFT JOIN keeps every draft row.
    LEFT JOIN systems s ON s.system_id = sol.system_id
    JOIN catalog_sources cs ON cs.source_id = sol.source_id
    ORDER BY gr.generator_key, gr.generator_version, gr.seed, sol.subject_key;"

section orbit_element_provenance "
    SELECT CONCAT_WS('|', sol.subject_key, p.element_key, p.provenance_class,
                     p.source_observation_key, p.formula_id,
                     p.reference_frame, p.assumption_note,
                     p.uncertainty_double, p.uncertainty_kind, p.inputs_json)
    FROM orbit_element_provenance p
    JOIN orbit_solutions sol ON sol.solution_id = p.solution_id
    ORDER BY sol.subject_key, p.element_key;"

section orbit_scientific_warnings "
    SELECT CONCAT_WS('|', sol.subject_key, w.warning_code, w.severity,
                     w.inputs_summary, w.diagnostics_json)
    FROM orbit_scientific_warnings w
    JOIN orbit_solutions sol ON sol.solution_id = w.solution_id
    ORDER BY sol.subject_key, w.warning_code;"

section orbit_apply_entries "
    SELECT CONCAT_WS('|', b.batch_hash, e.target_kind, e.target_key,
                     e.entry_hash, e.state, IFNULL(e.error_text, '-'))
    FROM orbit_apply_entries e
    JOIN orbit_apply_batches b ON b.batch_id = e.batch_id
    ORDER BY b.batch_hash, e.target_kind, e.target_key;"

# ── activation surface (K1007-012: activated orbits) ─────────────────────────
# Post-activation this holds the authorized activated orbits. The section is
# the direct, natural-key record of the activation surface: child body
# designation, the parent star's natural identity (parent system
# internal_designation — a star's own local_designation is NULL), the parent
# type, and every orbital element value. Surrogate ids (orbit_id, body_id,
# parent_body_id) and wall-clock created_at/updated_at stay excluded per the
# R063 convention; the element values are the stable scientific content and
# must be byte-identical across clean rebuilds.
section orbits "
    SELECT CONCAT_WS('|', s.internal_designation, b.local_designation,
                     ps.internal_designation, p.type_key,
                     o.semi_major_axis_m, o.eccentricity, o.inclination_deg,
                     o.lon_asc_node_deg, o.arg_periapsis_deg,
                     o.mean_anomaly_at_epoch_deg, o.epoch_game_us,
                     o.mu_m3_s2, o.mu_source, o.orbit_provenance)
    FROM orbits o
    JOIN celestial_bodies b ON b.body_id = o.body_id
    JOIN systems s ON s.system_id = b.system_id
    JOIN celestial_bodies p ON p.body_id = o.parent_body_id
    JOIN systems ps ON ps.system_id = p.system_id
    ORDER BY s.internal_designation, b.local_designation;"

# ── K1007-014 immutable asteroid completion ──────────────────────────────────
# Runtime depletion/respawn rows are intentionally excluded: clean rebuild
# comparisons cover only immutable procedural definitions and their ledgers.
section asteroid_generation_runs "
    SELECT CONCAT_WS('|', generator_key, generator_version, policy_version,
                     seed, config_identity, source_identity, requested_target,
                     completed_through, status)
    FROM asteroid_generation_runs
    ORDER BY generator_key, generator_version, policy_version, seed;"

section asteroid_generation_batches "
    SELECT CONCAT_WS('|', r.config_identity, r.source_identity,
                     b.first_ordinal, b.last_ordinal, b.system_count,
                     b.field_count, b.pocket_count, b.node_count,
                     b.canonical_hash)
    FROM asteroid_generation_batches b
    JOIN asteroid_generation_runs r
      ON r.asteroid_run_id = b.asteroid_run_id
    ORDER BY r.config_identity, b.first_ordinal;"

section asteroid_system_completions "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     c.system_ordinal, c.stable_key, c.outcome_code,
                     IFNULL(c.reason_code, '-'), c.requested_field_count,
                     c.rejected_field_count, c.generated_field_count,
                     c.source_input_hash, c.canonical_hash)
    FROM asteroid_system_completions c
    JOIN asteroid_generation_runs r
      ON r.asteroid_run_id = c.asteroid_run_id
    JOIN systems s ON s.system_id = c.system_id
    ORDER BY r.config_identity, c.system_ordinal;"

section asteroid_fields "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     f.stable_key, f.host_stable_key, f.host_mode,
                     f.reference_frame, f.confidence_tier, f.seed,
                     f.semi_major_axis_m, f.eccentricity,
                     f.inclination_deg, f.lon_asc_node_deg,
                     f.arg_periapsis_deg, f.mean_anomaly_at_epoch_deg,
                     f.epoch_game_us, f.mu_m3_s2, f.period_seconds,
                     f.width_fraction, f.angular_extent_deg,
                     f.source_input_hash, SHA2(f.canonical_text, 256),
                     f.canonical_hash)
    FROM asteroid_fields f
    JOIN asteroid_generation_runs r
      ON r.asteroid_run_id = f.asteroid_run_id
    JOIN systems s ON s.system_id = f.system_id
    ORDER BY r.config_identity, s.internal_designation, f.stable_key;"

section asteroid_resource_pockets "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     f.stable_key, p.stable_key, p.resource_kind, p.seed,
                     p.inner_axis_m, p.outer_axis_m,
                     p.center_mean_anomaly_deg, p.angular_extent_deg,
                     p.abundance_factor, SHA2(p.canonical_text, 256),
                     p.canonical_hash)
    FROM asteroid_resource_pockets p
    JOIN asteroid_fields f ON f.asteroid_field_id = p.asteroid_field_id
    JOIN asteroid_generation_runs r
      ON r.asteroid_run_id = f.asteroid_run_id
    JOIN systems s ON s.system_id = f.system_id
    ORDER BY r.config_identity, s.internal_designation,
             f.stable_key, p.stable_key;"

section asteroid_mineable_nodes "
    SELECT CONCAT_WS('|', r.config_identity, s.internal_designation,
                     f.stable_key, p.stable_key, n.stable_key, n.seed,
                     n.resource_kind, n.initial_quantity_kg,
                     n.radial_fraction, n.angular_offset_deg,
                     n.semi_major_axis_m, n.eccentricity,
                     n.inclination_deg, n.lon_asc_node_deg,
                     n.arg_periapsis_deg, n.mean_anomaly_at_epoch_deg,
                     n.epoch_game_us, n.mu_m3_s2, n.period_seconds,
                     n.source_input_hash, SHA2(n.canonical_text, 256),
                     n.canonical_hash)
    FROM asteroid_mineable_nodes n
    JOIN asteroid_fields f ON f.asteroid_field_id = n.asteroid_field_id
    JOIN asteroid_resource_pockets p
      ON p.asteroid_pocket_id = n.asteroid_pocket_id
    JOIN asteroid_generation_runs r
      ON r.asteroid_run_id = n.asteroid_run_id
    JOIN systems s ON s.system_id = n.system_id
    ORDER BY r.config_identity, s.internal_designation,
             f.stable_key, p.stable_key, n.stable_key;"

# ── counts (golden anchors) ──────────────────────────────────────────────────
section counts "
    SELECT CONCAT_WS('|', 'generation_runs', COUNT(*)) FROM generation_runs
    UNION ALL SELECT CONCAT_WS('|', 'orbit_apply_batches', COUNT(*)) FROM orbit_apply_batches
    UNION ALL SELECT CONCAT_WS('|', 'orbit_apply_entries', COUNT(*)) FROM orbit_apply_entries
    UNION ALL SELECT CONCAT_WS('|', 'orbit_solutions', COUNT(*)) FROM orbit_solutions
    UNION ALL SELECT CONCAT_WS('|', 'orbit_element_provenance', COUNT(*)) FROM orbit_element_provenance
    UNION ALL SELECT CONCAT_WS('|', 'orbit_scientific_warnings', COUNT(*)) FROM orbit_scientific_warnings
    UNION ALL SELECT CONCAT_WS('|', 'catalog_eligibility', COUNT(*)) FROM catalog_eligibility
    UNION ALL SELECT CONCAT_WS('|', 'catalog_sources', COUNT(*)) FROM catalog_sources
    UNION ALL SELECT CONCAT_WS('|', 'systems', COUNT(*)) FROM systems
    UNION ALL SELECT CONCAT_WS('|', 'celestial_bodies', COUNT(*)) FROM celestial_bodies
    UNION ALL SELECT CONCAT_WS('|', 'catalog_observations', COUNT(*)) FROM catalog_observations
    UNION ALL SELECT CONCAT_WS('|', 'body_provenance', COUNT(*)) FROM body_provenance
     UNION ALL SELECT CONCAT_WS('|', 'orbits', COUNT(*)) FROM orbits
     UNION ALL SELECT CONCAT_WS('|', 'universe_system_generation', COUNT(*)) FROM universe_system_generation
     UNION ALL SELECT CONCAT_WS('|', 'synthetic_system_populations', COUNT(*)) FROM synthetic_system_populations
     UNION ALL SELECT CONCAT_WS('|', 'synthetic_body_metadata', COUNT(*)) FROM synthetic_body_metadata
     UNION ALL SELECT CONCAT_WS('|', 'synthetic_orbit_decisions', COUNT(*)) FROM synthetic_orbit_decisions
     UNION ALL SELECT CONCAT_WS('|', 'synthetic_orbit_element_provenance', COUNT(*)) FROM synthetic_orbit_element_provenance
     UNION ALL SELECT CONCAT_WS('|', 'synthetic_moon_system_populations', COUNT(*)) FROM synthetic_moon_system_populations
     UNION ALL SELECT CONCAT_WS('|', 'generated_moon_outcomes',
         (SELECT COUNT(*) FROM moon_population_outcomes o JOIN generation_runs g
          ON g.run_id = o.generation_run_id
          WHERE g.generator_key = 'synthetic-moon-populate'))
      UNION ALL SELECT CONCAT_WS('|', 'generated_moon_entries',
          (SELECT COUNT(*) FROM moon_population_entries e JOIN generation_runs g
           ON g.run_id = e.generation_run_id
           WHERE g.generator_key = 'synthetic-moon-populate'))
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_generation_runs', COUNT(*)) FROM asteroid_generation_runs
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_generation_batches', COUNT(*)) FROM asteroid_generation_batches
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_system_completions', COUNT(*)) FROM asteroid_system_completions
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_fields', COUNT(*)) FROM asteroid_fields
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_resource_pockets', COUNT(*)) FROM asteroid_resource_pockets
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_mineable_nodes', COUNT(*)) FROM asteroid_mineable_nodes
      UNION ALL SELECT CONCAT_WS('|', 'asteroid_node_runtime_state', COUNT(*)) FROM asteroid_node_runtime_state
     UNION ALL SELECT CONCAT_WS('|', 'asteroid_field_properties', COUNT(*)) FROM asteroid_field_properties
    UNION ALL SELECT CONCAT_WS('|', 'schema_migrations', COUNT(*)) FROM schema_migrations
    ORDER BY 1;"

WHOLE="$(sha256sum "$OUT" | cut -d' ' -f1)"
printf '\nDUMP sha256: %s\n' "$WHOLE"
printf 'written: %s (%s bytes)\n' "$OUT" "$(wc -c < "$OUT")"
