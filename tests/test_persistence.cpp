// Kepler-1007 deterministic persistence validation test (K1007-010).
//
// CTest name: kepler_validation_persistence. ALWAYS registered; never
// touches a database, the network, or any environment. The whole apply path
// runs against an in-memory fake ICatalogConnection (the K1007-004 fake
// pattern), so the transactional engine — authorization gate, statement
// guard, rollback, ledger recovery — is fully exercised offline.
//
// Coverage (REQ-010-007a):
//   - mapping validation negatives: out-of-range / non-finite elements,
//     unknown mu_source vocabulary, P3-with-values, sky-frame on a
//     non-inclination element (OD-5), provenance shape violations, unknown
//     warning tokens, Blocked drafts, excluded-without-reason, bad hashes,
//     disordered subjects;
//   - determinism: identical inputs => identical canonical/batch hashes;
//     changed inputs => changed batch identity (REQ-010-004a/b);
//   - authorization gate: apply refused BEFORE any connection use when the
//     operator flag or the approved batch identity is absent/mismatched;
//   - fake-connection apply happy path: row/entry counts, batch lifecycle;
//   - fault injection at EVERY write/query boundary: rollback leaves zero
//     partial state (REQ-010-005c);
//   - recovery classification (§15): entry equal => skip, absent => write,
//     different => conflict; batch manifest-hash mismatch => conflict;
//     existing solution-row drift => conflict, identical => idempotent skip;
//   - statement audit: no UPDATE/DELETE on catalog_observations /
//     catalog_sources / orbits / celestial_bodies / systems; no DDL; the
//     only UPDATE is the batch state transition (REQ-010-006c).
//
// All checks are explicit result inspections (no assert) and remain active
// in Release.

#include "catalog/importer.hpp"
#include "generation/canonical.hpp"
#include "persistence/apply_engine.hpp"
#include "persistence/persistence.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace catalog = kepler::catalog;

namespace {

using catalog::DbParam;
using catalog::DbValue;
using catalog::ICatalogConnection;
using kepler::generation::DraftState;
using kepler::generation::ElementProvenance;
using kepler::generation::EligibilityDecision;
using kepler::generation::EligibilityRecord;
using kepler::generation::EligibilityResult;
using kepler::generation::OrbitDraft;
using kepler::generation::ProvenanceClass;
using kepler::generation::ReferenceFrame;
using kepler::persistence::ApplyAuthorization;
using kepler::persistence::ApplyManifest;
using kepler::persistence::ApplyStatus;
using kepler::persistence::EligibilityRow;
using kepler::persistence::OrbitApplyEngine;
using kepler::persistence::RunIdentity;
using kepler::persistence::SolutionBundle;
using kepler::persistence::SolutionRow;

int g_checks = 0;
int g_failures = 0;

void report(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

#define CHECK(cond) report(static_cast<bool>(cond), #cond)
#define CHECK_MSG(cond, msg) report(static_cast<bool>(cond), msg)

// ── Fake value/param helpers (K1007-004 test_catalog.cpp pattern) ────────

DbValue fake_int(std::int64_t value) {
    DbValue result;
    result.kind = DbValue::Kind::Integer;
    result.integer = value;
    return result;
}

DbValue fake_text(std::string value) {
    DbValue result;
    result.kind = DbValue::Kind::Text;
    result.text = std::move(value);
    return result;
}

DbValue fake_null() { return DbValue{}; }

// ── In-memory stand-in for the apply target ───────────────────────────────

// One state generation: `committed` holds visible rows; `staged` is a deep
// copy taken at begin() so ROLLBACK can restore it exactly (the fake's
// transaction semantics). Every write mutates `committed` directly; a
// rollback restores the snapshot. This is sufficient (and deterministic)
// because the engine either commits or rolls back within one apply.
class FakeApplyConnection : public ICatalogConnection {
public:
    // Row layouts (columns kept minimal but positional-stable):
    // runs:        run_id, generator_key, generator_version, seed, status
    // sources:     source_id, source_key, catalog_version
    // batches:     batch_id, batch_hash, generation_run_id, manifest_hash,
    //              state
    // solutions:   solution_id, generation_run_id, subject_key,
    //              canonical_hash, lifecycle_status
    // provenance:  solution_id, element_key, provenance_class
    // warnings:    solution_id, warning_code, severity
    // eligibility: generation_run_id, hostname, decision
    // entries:     batch_id, target_kind, target_key, entry_hash, state
    std::vector<std::vector<DbValue>> runs;
    std::vector<std::vector<DbValue>> sources;
    std::vector<std::vector<DbValue>> batches;
    std::vector<std::vector<DbValue>> solutions;
    std::vector<std::vector<DbValue>> provenance;
    std::vector<std::vector<DbValue>> warnings;
    std::vector<std::vector<DbValue>> eligibility;
    std::vector<std::vector<DbValue>> entries;

    // ── Fault injection ──
    std::size_t fail_execute_at = 0; // 1-based Nth execute fails (0=off)
    std::size_t fail_query_at = 0;   // 1-based Nth query fails (0=off)
    bool fail_commit = false;

    // ── Audit ──
    std::vector<std::string> statements; // every execute() SQL, in order
    std::vector<std::string> queries;    // every query() SQL, in order
    int begin_count = 0;
    int commit_count = 0;
    int rollback_count = 0;

    std::int64_t run_seq = 0;
    std::int64_t batch_seq = 0;
    std::int64_t solution_seq = 0;

    // ── Seeding helpers (pre-existing DB state) ──
    std::int64_t seed_run(const std::string& key,
                          const std::string& version, std::int64_t seed) {
        runs.push_back({fake_int(++run_seq), fake_text(key),
                        fake_text(version), fake_int(seed),
                        fake_text("completed")});
        return run_seq;
    }
    std::int64_t seed_source(const std::string& key,
                             const std::string& version) {
        sources.push_back({fake_int(static_cast<std::int64_t>(sources.size()) +
                                    1),
                           fake_text(key), fake_text(version)});
        return static_cast<std::int64_t>(sources.size());
    }
    void seed_batch(const std::string& batch_hash,
                    const std::string& manifest_hash) {
        batches.push_back({fake_int(++batch_seq), fake_text(batch_hash),
                           fake_int(1), fake_text(manifest_hash),
                           fake_text("writing")});
    }
    void seed_solution(std::int64_t run_id, const std::string& subject_key,
                       const std::string& canonical_hash,
                       const std::string& lifecycle) {
        solutions.push_back({fake_int(++solution_seq), fake_int(run_id),
                             fake_text(subject_key),
                             fake_text(canonical_hash),
                             fake_text(lifecycle)});
    }

    bool execute(std::string_view sql, const std::vector<DbParam>& params,
                 std::int64_t& last_insert_id_out,
                 std::string& error_out) override {
        statements.emplace_back(sql);
        last_insert_id_out = 0;
        if (fail_execute_at > 0 &&
            statements.size() >= fail_execute_at) {
            error_out = "fake execute failure";
            return false;
        }
        if (sql.rfind("INSERT INTO generation_runs", 0) == 0) {
            // Uniqueness of (generator_key, generator_version, seed) is
            // the runner's job; the fake mirrors the UNIQUE constraint.
            for (const auto& row : runs) {
                if (row[1].text == params[0].text &&
                    row[2].text == params[1].text &&
                    row[3].integer == params[2].integer) {
                    error_out = "fake: duplicate generation run triple";
                    return false;
                }
            }
            runs.push_back({fake_int(++run_seq), fake_text(params[0].text),
                            fake_text(params[1].text), fake_int(params[2].integer),
                            fake_text("completed")});
            last_insert_id_out = run_seq;
            return true;
        }
        if (sql.rfind("INSERT INTO orbit_apply_batches", 0) == 0) {
            for (const auto& row : batches) {
                if (row[1].text == params[0].text) {
                    error_out = "fake: duplicate batch_hash";
                    return false;
                }
            }
            batches.push_back({fake_int(++batch_seq), fake_text(params[0].text),
                               fake_int(params[1].integer),
                               fake_text(params[2].text),
                               fake_text("writing")});
            last_insert_id_out = batch_seq;
            return true;
        }
        if (sql.rfind("INSERT INTO orbit_solutions", 0) == 0) {
            solutions.push_back(
                {fake_int(++solution_seq), fake_int(params[0].integer),
                 fake_text(params[2].text), fake_text(params[15].text),
                 fake_text("draft")});
            last_insert_id_out = solution_seq;
            return true;
        }
        if (sql.rfind("INSERT INTO orbit_element_provenance", 0) == 0) {
            provenance.push_back({fake_int(params[0].integer),
                                  fake_text(params[1].text),
                                  fake_text(params[2].text)});
            return true;
        }
        if (sql.rfind("INSERT INTO orbit_scientific_warnings", 0) == 0) {
            warnings.push_back({fake_int(params[0].integer),
                                fake_text(params[1].text),
                                fake_text(params[2].text)});
            return true;
        }
        if (sql.rfind("INSERT INTO catalog_eligibility", 0) == 0) {
            eligibility.push_back({fake_int(params[0].integer),
                                   fake_text(params[1].text),
                                   fake_text(params[2].text)});
            return true;
        }
        if (sql.rfind("INSERT INTO orbit_apply_entries", 0) == 0) {
            entries.push_back({fake_int(params[0].integer),
                               fake_text(params[1].text),
                               fake_text(params[2].text),
                               fake_text(params[3].text),
                               fake_text("written")});
            return true;
        }
        if (sql.rfind("UPDATE orbit_apply_batches", 0) == 0) {
            if (sql.find("SET state = 'committed'") == std::string::npos) {
                error_out = "fake: unexpected UPDATE shape";
                return false;
            }
            for (auto& row : batches) {
                if (row[0].integer == params[0].integer) {
                    row[4] = fake_text("committed");
                    return true;
                }
            }
            error_out = "fake: UPDATE matched no batch";
            return false;
        }
        error_out = "fake: unknown statement '" + std::string(sql.substr(0, 40)) +
                    "'";
        return false;
    }

    bool query(std::string_view sql, const std::vector<DbParam>& params,
               std::vector<std::vector<DbValue>>& rows_out,
               std::string& error_out) override {
        rows_out.clear();
        queries.emplace_back(sql);
        if (fail_query_at > 0 && queries.size() >= fail_query_at) {
            error_out = "fake query failure";
            return false;
        }
        if (sql.find("FROM generation_runs") != std::string_view::npos) {
            for (const auto& row : runs) {
                if (row[1].text == params[0].text &&
                    row[2].text == params[1].text &&
                    row[3].integer == params[2].integer) {
                    rows_out.push_back({fake_int(row[0].integer)});
                    return true;
                }
            }
            return true;
        }
        if (sql.find("FROM catalog_sources") != std::string_view::npos) {
            for (const auto& row : sources) {
                if (row[1].text == params[0].text &&
                    row[2].text == params[1].text) {
                    rows_out.push_back({fake_int(row[0].integer)});
                    return true;
                }
            }
            return true;
        }
        if (sql.find("FROM orbit_apply_batches") != std::string_view::npos) {
            for (const auto& row : batches) {
                if (row[1].text == params[0].text) {
                    rows_out.push_back(
                        {fake_int(row[0].integer), fake_text(row[3].text)});
                    return true;
                }
            }
            return true;
        }
        if (sql.find("FROM orbit_apply_entries") != std::string_view::npos) {
            for (const auto& row : entries) {
                if (row[0].integer == params[0].integer) {
                    rows_out.push_back({fake_text(row[1].text),
                                        fake_text(row[2].text),
                                        fake_text(row[3].text)});
                }
            }
            return true;
        }
        if (sql.find("FROM orbit_solutions") != std::string_view::npos) {
            for (const auto& row : solutions) {
                if (row[1].integer == params[0].integer &&
                    row[2].text == params[1].text) {
                    rows_out.push_back({fake_int(row[0].integer),
                                        fake_text(row[3].text),
                                        fake_text(row[4].text)});
                    return true;
                }
            }
            return true;
        }
        error_out = "fake: unknown query '" +
                    std::string(sql.substr(0, 40)) + "'";
        return false;
    }

    bool begin(std::string& error_out) override {
        ++begin_count;
        // Real transaction semantics: deep-copy every table so rollback()
        // can restore the exact pre-transaction state.
        snapshot_runs = runs;
        snapshot_sources = sources;
        snapshot_batches = batches;
        snapshot_solutions = solutions;
        snapshot_provenance = provenance;
        snapshot_warnings = warnings;
        snapshot_eligibility = eligibility;
        snapshot_entries = entries;
        error_out.clear();
        return true;
    }
    bool commit(std::string& error_out) override {
        if (fail_commit) {
            error_out = "fake commit failure";
            return false;
        }
        ++commit_count;
        return true;
    }
    bool rollback(std::string& error_out) override {
        ++rollback_count;
        runs = snapshot_runs;
        sources = snapshot_sources;
        batches = snapshot_batches;
        solutions = snapshot_solutions;
        provenance = snapshot_provenance;
        warnings = snapshot_warnings;
        eligibility = snapshot_eligibility;
        entries = snapshot_entries;
        error_out.clear();
        return true;
    }

    // True when the fake holds zero APPLIED state (all rollback checks).
    // `sources` is pre-existing catalog state (a fixture), never written by
    // apply, so it is excluded here.
    bool state_empty() const {
        return runs.empty() && batches.empty() && solutions.empty() &&
               provenance.empty() && warnings.empty() &&
               eligibility.empty() && entries.empty();
    }

private:
    std::vector<std::vector<DbValue>> snapshot_runs;
    std::vector<std::vector<DbValue>> snapshot_sources;
    std::vector<std::vector<DbValue>> snapshot_batches;
    std::vector<std::vector<DbValue>> snapshot_solutions;
    std::vector<std::vector<DbValue>> snapshot_provenance;
    std::vector<std::vector<DbValue>> snapshot_warnings;
    std::vector<std::vector<DbValue>> snapshot_eligibility;
    std::vector<std::vector<DbValue>> snapshot_entries;
};

// ── Fixtures ───────────────────────────────────────────────────────────────

RunIdentity make_run() {
    RunIdentity run;
    run.generator_key = "universe-populate";
    run.generator_version = "0.1.0";
    run.seed = 20261215;
    run.config_identity = std::string(64, 'a');
    run.snapshot_sha256 = std::string(64, 'b');
    run.snapshot_bytes = 15296268;
    run.catalog_version = "20261214T211546Z";
    run.source_key = "nasa-nexsci-pscomppars";
    run.solution_namespace = "pscomppars:k1007-004";
    return run;
}

// One fully observed element provenance record (valid shape).
ElementProvenance observed_element(const std::string& key,
                                   const std::string& obs_key) {
    ElementProvenance element;
    element.element_key = key;
    element.provenance_class = ProvenanceClass::Observed;
    element.source_observation_key = obs_key;
    element.reference_frame =
        key == "inclination_deg" ? ReferenceFrame::Sky
                                 : ReferenceFrame::NotApplicable;
    return element;
}

// A Completed draft: all 8 elements observed, in-range values, one
// mu_crosscheck_mismatch flag (mixed_source coherence).
OrbitDraft make_completed_draft(const std::string& planet,
                                bool with_flag = true) {
    OrbitDraft draft;
    draft.planet = planet;
    draft.system = "Kepler-1007";
    draft.state = DraftState::Completed;
    draft.semi_major_axis_m = 0.05;
    draft.eccentricity = 0.1;
    draft.inclination_deg = 89.5; // sky frame stays sky (OD-5)
    draft.lon_asc_node_deg = 10.0;
    draft.arg_periapsis_deg = 20.0;
    draft.mean_anomaly_at_epoch_deg = 359.9;
    draft.epoch_game_us = 0;
    draft.mu_m3_s2 = 1.0e12;
    draft.mu_source = "derived_from_relative_orbit";
    draft.dominant_observation_key = "pl_orbsmax";
    draft.elements = {
        observed_element("semi_major_axis_m", "pl_orbsmax"),
        observed_element("eccentricity", "pl_orbeccen"),
        observed_element("inclination_deg", "pl_orbincl"),
        observed_element("lon_asc_node_deg", "generated"),
        observed_element("arg_periapsis_deg", "generated"),
        observed_element("mean_anomaly_at_epoch_deg", "generated"),
        observed_element("epoch_game_us", "pl_orbtper"),
        observed_element("mu_m3_s2", "derived"),
    };
    if (with_flag) {
        draft.flags.push_back(
            "mu_crosscheck_mismatch: recomputed vs derived disagree");
    }
    return draft;
}

// An Uncompleted draft (P3_deferred: no elements, no provenance).
OrbitDraft make_uncompleted_draft(const std::string& planet) {
    OrbitDraft draft;
    draft.planet = planet;
    draft.system = "Kepler-1007";
    draft.state = DraftState::Uncompleted;
    draft.reason = "no_scale_element";
    return draft;
}

EligibilityRecord make_eligible_record(const std::string& hostname) {
    EligibilityRecord record;
    record.hostname = hostname;
    record.decision = EligibilityDecision::Eligible;
    record.basis_hash = std::string(64, 'c');
    record.policy_version = "k1007-elig-v1";
    return record;
}

EligibilityRecord make_excluded_record(const std::string& hostname) {
    EligibilityRecord record = make_eligible_record(hostname);
    record.decision = EligibilityDecision::Excluded;
    record.reason_code = "host_mass_unavailable";
    record.reason_detail = "no host mass input";
    return record;
}

ApplyManifest make_manifest(std::vector<OrbitDraft>* drafts_out = nullptr) {
    const RunIdentity run = make_run();
    std::vector<OrbitDraft> drafts = {
        make_completed_draft("Kepler-1007 b"),
        make_completed_draft("Kepler-1007 c", /*with_flag=*/false),
        make_uncompleted_draft("Kepler-1007 d"),
    };
    std::sort(drafts.begin(), drafts.end(),
              [](const OrbitDraft& a, const OrbitDraft& b) {
                  return a.planet < b.planet;
              });
    EligibilityResult eligibility;
    eligibility.decisions = {make_eligible_record("Kepler-1007"),
                             make_excluded_record("Beta-1")};
    std::sort(eligibility.decisions.begin(), eligibility.decisions.end(),
              [](const EligibilityRecord& a, const EligibilityRecord& b) {
                  return a.hostname < b.hostname;
              });
    ApplyManifest manifest;
    std::string error;
    const kepler::persistence::MapResult mapped =
        kepler::persistence::build_manifest(run, drafts, eligibility,
                                            manifest, error);
    // Every caller in this file uses valid fixtures; a failure here is a
    // test-infrastructure defect, so fail loudly but keep the harness.
    if (!mapped.ok) {
        std::cerr << "FAIL: fixture manifest build failed: " << error << '\n';
        ++g_failures;
    }
    if (drafts_out != nullptr) {
        *drafts_out = std::move(drafts);
    }
    return manifest;
}

// Counts every ledger entry the engine would write for a manifest.
std::size_t expected_entry_count(const ApplyManifest& manifest) {
    std::size_t count = manifest.eligibility.size();
    for (const SolutionBundle& bundle : manifest.bundles) {
        ++count; // solution
        count += bundle.provenance.size();
        count += bundle.warnings.size();
    }
    return count;
}

// ── 1. Mapping validation negatives (pure functions) ─────────────────────

void test_mapping_negatives() {
    const RunIdentity run = make_run();
    SolutionBundle bundle;
    std::string error;

    // Baseline: the good draft maps.
    OrbitDraft good = make_completed_draft("Kepler-1007 b");
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(good, run, bundle, error).ok,
              "valid Completed draft maps");

    // Out-of-range eccentricity.
    OrbitDraft ecc = good;
    ecc.eccentricity = 1.0;
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(ecc, run, bundle, error).ok &&
                  !error.empty(),
              "eccentricity e = 1.0 is rejected");
    ecc.eccentricity = -0.1;
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(ecc, run, bundle, error).ok,
              "negative eccentricity is rejected");

    // Non-finite values.
    OrbitDraft nan = good;
    nan.inclination_deg = std::numeric_limits<double>::quiet_NaN();
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(nan, run, bundle, error).ok,
              "NaN inclination is rejected");
    OrbitDraft inf = good;
    inf.semi_major_axis_m = std::numeric_limits<double>::infinity();
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(inf, run, bundle, error).ok,
              "infinite semi-major axis is rejected");

    // Angle outside [0, 360).
    OrbitDraft angle = good;
    angle.lon_asc_node_deg = 360.0;
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(angle, run, bundle, error).ok,
              "angle 360 is rejected ([0, 360) only)");

    // Unknown mu_source vocabulary.
    OrbitDraft mu = good;
    mu.mu_source = "made_up_source";
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(mu, run, bundle, error).ok,
              "unknown mu_source is rejected (closed vocabulary)");
    mu.mu_source = "estimated";
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(mu, run, bundle, error).ok,
              "vocabulary mu_source 'estimated' is accepted");

    // OD-5: sky frame on a non-inclination element fails closed.
    OrbitDraft sky = good;
    sky.elements[0].reference_frame = ReferenceFrame::Sky; // semi_major_axis_m
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(sky, run, bundle, error).ok,
              "sky frame on non-inclination element is rejected (OD-5)");

    // Provenance shape violation: observed without a source key.
    OrbitDraft shape = good;
    shape.elements[0].source_observation_key.reset();
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(shape, run, bundle, error).ok,
              "observed provenance without source key is rejected");

    // Unknown warning token fails closed (never silently dropped).
    OrbitDraft flag = good;
    flag.flags.push_back("totally_unknown_flag");
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(flag, run, bundle, error).ok,
              "unknown warning token is rejected");

    // Known tokens map to the documented W-codes.
    OrbitDraft warn = good;
    warn.flags.clear();
    warn.flags.push_back("low_quality_tperi: period uncertainty large");
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(warn, run, bundle, error).ok &&
                  bundle.warnings.size() == 1 &&
                  bundle.warnings[0].warning_code == "W-06",
              "low_quality_tperi maps to W-06");
    warn.flags.clear();
    warn.flags.push_back("normalization_guard:eccentricity");
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(warn, run, bundle, error).ok &&
                  bundle.warnings.size() == 1 &&
                  bundle.warnings[0].severity == "error",
              "normalization_guard maps to error severity");

    // Blocked drafts never persist.
    OrbitDraft blocked = good;
    blocked.state = DraftState::Blocked;
    blocked.reason = "unexpected_unit";
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(blocked, run, bundle, error).ok,
              "Blocked draft is rejected (stage-2 gate)");

    // Uncompleted => P3_deferred with NO element values.
    OrbitDraft uncompleted = make_uncompleted_draft("Kepler-1007 d");
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(uncompleted, run, bundle, error).ok,
              "Uncompleted draft maps");
    CHECK_MSG(bundle.solution.selected_rung == "P3_deferred" &&
                  !bundle.solution.semi_major_axis_m.has_value() &&
                  !bundle.solution.eccentricity.has_value() &&
                  !bundle.solution.inclination_deg.has_value() &&
                  !bundle.solution.mu_m3_s2.has_value() &&
                  !bundle.solution.mu_source.has_value() &&
                  bundle.provenance.empty(),
              "P3_deferred carries no element values (ck_sol_p3_null)");

    // Empty subject identity.
    OrbitDraft empty = good;
    empty.planet.clear();
    CHECK_MSG(!kepler::persistence::map_draft_to_bundle(empty, run, bundle, error).ok,
              "empty subject identity is rejected");

    // Eligibility negatives.
    EligibilityRow row;
    EligibilityRecord eligible = make_eligible_record("Kepler-1007");
    CHECK_MSG(kepler::persistence::map_eligibility_record(eligible, row, error).ok,
              "eligible record maps");
    EligibilityRecord excluded_no_reason = make_excluded_record("Beta-1");
    excluded_no_reason.reason_code.clear();
    CHECK_MSG(!kepler::persistence::map_eligibility_record(excluded_no_reason, row, error).ok,
              "excluded without reason_code is rejected (ck_elig_excluded_shape)");
    EligibilityRecord bad_hash = make_eligible_record("Kepler-1007");
    bad_hash.basis_hash = "not-a-hash";
    CHECK_MSG(!kepler::persistence::map_eligibility_record(bad_hash, row, error).ok,
              "non-hex basis_hash is rejected");

    // Disordered / duplicate subjects in build_manifest.
    ApplyManifest manifest;
    const std::vector<OrbitDraft> disordered = {
        make_completed_draft("Kepler-1007 c", false),
        make_completed_draft("Kepler-1007 b"),
    };
    EligibilityResult empty_elig;
    CHECK_MSG(!kepler::persistence::build_manifest(run, disordered, empty_elig, manifest, error).ok,
              "disordered subjects are rejected");
    const std::vector<OrbitDraft> duplicated = {
        make_completed_draft("Kepler-1007 b", false),
        make_completed_draft("Kepler-1007 b", false),
    };
    CHECK_MSG(!kepler::persistence::build_manifest(run, duplicated, empty_elig, manifest, error).ok,
              "duplicate subjects are rejected");

    // Invalid run identity.
    RunIdentity bad_run = make_run();
    bad_run.generator_key.clear();
    CHECK_MSG(!bad_run.valid(), "empty generator_key invalidates the run identity");
}

// ── 2. Determinism (REQ-010-004a/b) ───────────────────────────────────────

void test_determinism() {
    const ApplyManifest first = make_manifest();
    const ApplyManifest second = make_manifest();
    CHECK_MSG(!first.batch_hash.empty() && !first.manifest_hash.empty(),
              "manifest carries both identities");
    CHECK_MSG(first.batch_hash == second.batch_hash &&
                  first.manifest_hash == second.manifest_hash,
              "identical inputs produce identical batch/manifest hashes");

    // Row-level canonical hashes are stable across independent mappings.
    const RunIdentity run = make_run();
    SolutionBundle bundle_a;
    SolutionBundle bundle_b;
    std::string error;
    OrbitDraft draft = make_completed_draft("Kepler-1007 b");
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(draft, run, bundle_a, error).ok &&
                  kepler::persistence::map_draft_to_bundle(draft, run, bundle_b, error).ok,
              "both mappings succeed");
    CHECK_MSG(bundle_a.solution.canonical_hash == bundle_b.solution.canonical_hash &&
                  kepler::persistence::solution_entry_hash(bundle_a.solution) ==
                      kepler::persistence::solution_entry_hash(bundle_b.solution),
              "canonical/entry hashes are deterministic");

    // Changed content => changed identity (never a silent replacement).
    OrbitDraft changed = make_completed_draft("Kepler-1007 b");
    changed.eccentricity = 0.2;
    SolutionBundle changed_bundle;
    CHECK_MSG(kepler::persistence::map_draft_to_bundle(changed, run, changed_bundle, error).ok,
              "changed draft maps");
    CHECK_MSG(changed_bundle.solution.canonical_hash !=
                  bundle_a.solution.canonical_hash,
              "changed element values change the canonical hash");
    std::vector<OrbitDraft> drafts = {changed};
    ApplyManifest changed_manifest;
    EligibilityResult empty_elig;
    CHECK_MSG(kepler::persistence::build_manifest(run, drafts, empty_elig, changed_manifest, error).ok,
              "changed manifest builds");
    CHECK_MSG(changed_manifest.batch_hash != first.batch_hash,
              "changed inputs change the batch identity");

    // Different run identity (same drafts) => different hashes.
    RunIdentity other_run = make_run();
    other_run.seed = other_run.seed + 1;
    ApplyManifest other_manifest;
    CHECK_MSG(kepler::persistence::build_manifest(other_run, drafts, empty_elig, other_manifest, error).ok,
              "other-run manifest builds");
    CHECK_MSG(other_manifest.batch_hash != changed_manifest.batch_hash,
              "a different run identity changes the batch identity");
}

// ── 3. Authorization gate (REQ-010-005b) ──────────────────────────────────

void test_authorization_gate() {
    const ApplyManifest manifest = make_manifest();

    // No operator flag: refused, zero statements, zero transactions.
    {
        FakeApplyConnection fake;
        OrbitApplyEngine engine(fake);
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, ApplyAuthorization{});
        CHECK_MSG(apply_report.status == ApplyStatus::AuthorizationRefused,
                  "missing --apply is refused");
        CHECK_MSG(fake.statements.empty() && fake.queries.empty() &&
                      fake.begin_count == 0,
                  "refusal happens BEFORE any connection use");
    }

    // Flag but no approved batch identity.
    {
        FakeApplyConnection fake;
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::AuthorizationRefused,
                  "missing approved batch identity is refused");
        CHECK_MSG(fake.statements.empty() && fake.begin_count == 0,
                  "refusal happens BEFORE any connection use (no identity)");
    }

    // Mismatched approved identity.
    {
        FakeApplyConnection fake;
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = std::string(64, '0');
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::AuthorizationRefused,
                  "mismatched approved batch identity is refused");
        CHECK_MSG(fake.statements.empty() && fake.begin_count == 0,
                  "refusal happens BEFORE any connection use (mismatch)");
    }

    // Manifest without identities (not built by build_manifest).
    {
        FakeApplyConnection fake;
        OrbitApplyEngine engine(fake);
        ApplyManifest empty;
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = "whatever";
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(empty, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Failed,
                  "identity-less manifest fails closed");
        CHECK_MSG(fake.statements.empty(),
                  "identity-less manifest never reaches the connection");
    }
}

// ── 4. Happy path + statement audit (REQ-010-006c) ───────────────────────

void test_happy_path_and_audit() {
    const ApplyManifest manifest = make_manifest();
    FakeApplyConnection fake;
    fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");

    OrbitApplyEngine engine(fake);
    ApplyAuthorization authorization;
    authorization.apply_authorized = true;
    authorization.approved_batch_hash = manifest.batch_hash;
    const kepler::persistence::ApplyReport apply_report =
        engine.apply(manifest, authorization);

    CHECK_MSG(apply_report.status == ApplyStatus::Committed, "happy path commits");
    CHECK_MSG(apply_report.error.empty(), "no error on the happy path");
    CHECK_MSG(fake.commit_count == 1 && fake.rollback_count == 0,
              "exactly one commit, no rollback");
    CHECK_MSG(fake.begin_count == 1, "exactly one transaction");
    const std::size_t entries = expected_entry_count(manifest);
    CHECK_MSG(apply_report.written == entries &&
                  fake.entries.size() == entries,
              "every target produced exactly one ledger entry");
    CHECK_MSG(apply_report.skipped == 0, "fresh apply skips nothing");
    CHECK_MSG(fake.solutions.size() == manifest.bundles.size(),
              "one solution row per bundle");
    CHECK_MSG(fake.provenance.size() == 16,
              "16 provenance rows (2 completed drafts x 8 elements)");
    CHECK_MSG(fake.eligibility.size() == 2, "eligibility rows written");
    CHECK_MSG(fake.batches.size() == 1 &&
                  fake.batches[0][4].text == "committed",
              "batch row ends in state 'committed'");
    CHECK_MSG(fake.runs.size() == 1, "one generation_runs row resolved");

    // Statement audit: the protected-table contract.
    const std::regex standalone_orbits(R"(\borbits\b)");
    bool no_delete = true;
    bool no_ddl = true;
    bool no_observation_access = true;
    bool sources_select_only = true;
    int update_count = 0;
    for (const std::string& sql : engine.statements_executed()) {
        if (sql.rfind("DELETE", 0) == 0 || sql.find("DELETE ") != std::string::npos) {
            no_delete = false;
        }
        if (sql.find("DROP ") != std::string::npos ||
            sql.find("TRUNCATE") != std::string::npos ||
            sql.find("ALTER ") != std::string::npos ||
            sql.find("REPLACE ") != std::string::npos) {
            no_ddl = false;
        }
        if (sql.find("catalog_observations") != std::string::npos) {
            no_observation_access = false;
        }
        if (sql.find("catalog_sources") != std::string::npos &&
            sql.rfind("SELECT", 0) != 0) {
            sources_select_only = false;
        }
        if (std::regex_search(sql, standalone_orbits)) {
            no_delete = false; // `orbits` must never be touched
        }
        if (sql.rfind("UPDATE", 0) == 0) {
            ++update_count;
            if (sql.find("UPDATE orbit_apply_batches SET state = 'committed'") !=
                0) {
                no_delete = false;
            }
        }
    }
    CHECK_MSG(no_delete, "no DELETE and no `orbits` access anywhere");
    CHECK_MSG(no_ddl, "no DDL / REPLACE in any statement");
    CHECK_MSG(no_observation_access,
              "catalog_observations is never touched by apply");
    CHECK_MSG(sources_select_only, "catalog_sources is SELECT-only");
    CHECK_MSG(update_count == 1, "the only UPDATE is the batch state transition");

    // Solution rows are inserted as lifecycle 'draft' (never auto-approved).
    bool all_draft = !fake.solutions.empty();
    for (const auto& row : fake.solutions) {
        if (row[4].text != "draft") {
            all_draft = false;
        }
    }
    CHECK_MSG(all_draft, "every inserted solution row has lifecycle 'draft'");
}

// ── 5. Fault injection: rollback leaves zero partial state ────────────────

void test_fault_injection() {
    // Count the write/query boundaries of a fresh apply to enumerate them.
    {
        FakeApplyConnection probe;
        probe.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        const ApplyManifest manifest = make_manifest();
        OrbitApplyEngine engine(probe);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Committed,
                  "probe run commits (baseline for fault enumeration)");
    }

    FakeApplyConnection probe;
    probe.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
    const ApplyManifest manifest = make_manifest();
    {
        OrbitApplyEngine engine(probe);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        engine.apply(manifest, authorization);
    }
    const std::size_t execute_count = probe.statements.size();
    const std::size_t query_count = probe.queries.size();

    // Every execute boundary: the Nth failure rolls back with zero state.
    for (std::size_t n = 1; n <= execute_count; ++n) {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        fake.fail_execute_at = n;
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        const bool ok = apply_report.status == ApplyStatus::Failed &&
                        fake.rollback_count == 1 && fake.commit_count == 0 &&
                        fake.state_empty();
        std::ostringstream what;
        what << "execute failure #" << n << " rolls back to zero state";
        CHECK_MSG(ok, what.str());
    }

    // Every query boundary.
    for (std::size_t n = 1; n <= query_count; ++n) {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        fake.fail_query_at = n;
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        const bool ok = apply_report.status == ApplyStatus::Failed &&
                        fake.rollback_count == 1 && fake.commit_count == 0 &&
                        fake.state_empty();
        std::ostringstream what;
        what << "query failure #" << n << " rolls back to zero state";
        CHECK_MSG(ok, what.str());
    }

    // Commit failure: rolled back, zero state, never reported committed.
    {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        fake.fail_commit = true;
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Failed &&
                      fake.rollback_count == 1 && fake.state_empty(),
                  "commit failure rolls back to zero state");
    }

    // Missing catalog source: refused before any write.
    {
        FakeApplyConnection fake;
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Failed &&
                      fake.state_empty() && fake.commit_count == 0,
                  "missing catalog_sources row fails closed with zero state");
    }
}

// ── 6. Recovery classification (§14–§15) ──────────────────────────────────

void test_recovery() {
    const ApplyManifest manifest = make_manifest();

    // Re-run after a successful commit: every entry equal => skip, zero
    // writes, still committed (idempotent).
    {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        {
            OrbitApplyEngine engine(fake);
            const kepler::persistence::ApplyReport first =
                engine.apply(manifest, authorization);
            CHECK_MSG(first.status == ApplyStatus::Committed,
                      "first apply commits");
        }
        OrbitApplyEngine engine(fake);
        const kepler::persistence::ApplyReport second =
            engine.apply(manifest, authorization);
        CHECK_MSG(second.status == ApplyStatus::Committed,
                  "re-apply stays committed");
        CHECK_MSG(second.written == 0 &&
                      second.skipped == expected_entry_count(manifest),
                  "re-apply skips every entry (idempotent)");
        CHECK_MSG(fake.batches.size() == 1 &&
                      fake.solutions.size() == manifest.bundles.size(),
                  "re-apply creates no duplicate rows");
    }

    // Batch identity reused with a DIFFERENT manifest hash: conflict.
    {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        fake.seed_batch(manifest.batch_hash, std::string(64, 'd'));
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Conflict &&
                      !apply_report.conflicts.empty() && fake.rollback_count == 1 &&
                      fake.commit_count == 0,
                  "batch/manifest hash mismatch is a conflict (rollback)");
    }

    // Existing solution row with a DIFFERENT canonical hash: conflict;
    // locked lifecycle rows are never overwritten.
    {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        const std::int64_t run_id = fake.seed_run("universe-populate",
                                                  "0.1.0", 20261215);
        fake.seed_solution(run_id, "Kepler-1007 b", std::string(64, 'e'),
                           "applied"); // write-locked lifecycle
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Conflict &&
                      fake.rollback_count == 1,
                  "solution canonical_hash drift is a conflict");
        CHECK_MSG(fake.solutions.size() == 1 &&
                      fake.solutions[0][3].text == std::string(64, 'e') &&
                      fake.solutions[0][4].text == "applied",
                  "the conflicting solution row was NOT overwritten");
    }

    // Existing solution row with the IDENTICAL canonical hash: idempotent
    // skip (the row is kept, the ledger entry is recorded).
    {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        const std::int64_t run_id = fake.seed_run("universe-populate",
                                                  "0.1.0", 20261215);
        fake.seed_solution(run_id, "Kepler-1007 b",
                           manifest.bundles[0].solution.canonical_hash,
                           "draft");
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Committed,
                  "identical existing solution row commits (idempotent)");
        // The manifest holds 3 bundles; only 'Kepler-1007 b' was pre-seeded
        // (reused, not duplicated); 'c' and 'd' are inserted normally.
        std::size_t b_rows = 0;
        for (const auto& row : fake.solutions) {
            if (row[2].text == "Kepler-1007 b") {
                ++b_rows;
            }
        }
        CHECK_MSG(fake.solutions.size() == manifest.bundles.size() && b_rows == 1,
                  "the identical solution row was not duplicated");
        CHECK_MSG(apply_report.skipped >= 1,
                  "the identical row counts as skipped");
    }

    // Ledger entry with a DIFFERENT hash for an otherwise-fresh target:
    // conflict (pre-seeded partial batch from an interrupted earlier run).
    {
        FakeApplyConnection fake;
        fake.seed_source("nasa-nexsci-pscomppars", "20261214T211546Z");
        // Pre-create the batch row so its id is stable, then a stale entry.
        fake.seed_batch(manifest.batch_hash, manifest.manifest_hash);
        const std::int64_t batch_id = fake.batches[0][0].integer;
        fake.entries.push_back({fake_int(batch_id), fake_text("solution"),
                                fake_text("Kepler-1007 b"),
                                fake_text(std::string(64, 'f')),
                                fake_text("written")});
        OrbitApplyEngine engine(fake);
        ApplyAuthorization authorization;
        authorization.apply_authorized = true;
        authorization.approved_batch_hash = manifest.batch_hash;
        const kepler::persistence::ApplyReport apply_report =
            engine.apply(manifest, authorization);
        CHECK_MSG(apply_report.status == ApplyStatus::Conflict,
                  "stale ledger hash is a conflict (owner review)");
        CHECK_MSG(fake.commit_count == 0 && fake.rollback_count == 1,
                  "the conflicted run rolls back");
    }
}

} // namespace

int main() {
    test_mapping_negatives();
    test_determinism();
    test_authorization_gate();
    test_happy_path_and_audit();
    test_fault_injection();
    test_recovery();

    std::cout << "kepler_validation_persistence: " << g_checks << " checks, "
              << g_failures << " failures\n";
    if (g_failures != 0) {
        std::cout << "KEPLER-1007: persistence validation FAILED\n";
        return EXIT_FAILURE;
    }
    std::cout << "KEPLER-1007: persistence validation verified\n";
    return EXIT_SUCCESS;
}
