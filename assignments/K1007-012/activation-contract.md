# K1007-012 Phase 2 — Activation Contract

Gated, transactional activation of owner-approved orbit drafts into `orbits`
(REQ-012-004/005). This contract is the design of record for
`src/activation/` and the `kepler1007-orbit-activate` vehicle; implementation
must match it, and any deviation must be recorded here before the code lands.

Authority: owner directive 2026-12-16 (D-012-07, proceed under Hybrid C
without individual approval for routine scientific-data decisions) and the
recorded decision mapping D-012-08 (211 approve / 2 defer). Scientific policy:
`scientific-activation-policy.md` (K1007-009 Hybrid C as applied by this
assignment). Database: the existing rebuildable `kepler1007` development
database only (pre-LIVE policy, AGENTS.md).

## 1. Inputs and their identities

| Input | Role | Identity pin |
|---|---|---|
| `evidence/review-manifest-v1.json` | Phase 1 classification (UNAPPROVED, 213 pending) | `state_hash 433ba8d3453f92cc3c534c93fc77a4aa9686b816517f99580e21c1b87a42d6c9`; file sha256 recorded in the decisions artifact |
| `evidence/activation-decisions-v1.json` | The authorized decisions (this milestone's record of D-012-08) | `status: APPROVED`; file sha256 = ledger `manifest_hash`; reviewed by the operator at preview and supplied by hash at apply |
| `generate-activation-decisions.py` | Deterministic generator of the decisions artifact from the review manifest | Retained; re-running on the same manifest must reproduce the artifact byte-identically |
| Database rows | Target state | Per-candidate `canonical_hash` (expected in the decisions artifact) + `lifecycle_status`; generation run triple `universe-populate / 0.1.0 / 20261215` |

### 1.1 Decisions artifact schema (version 1)

```
decisions_version: 1
assignment: "K1007-012"
status: "APPROVED"            (anything else refuses activation)
authority: text                (D-012-07/D-012-08 citation)
review_manifest: {path, sha256, state_hash}
target_run: {generator_key, generator_version, seed}
counts: {total, approve, defer, reject}
candidates[]: {solution_key, subject_key, expected_canonical_hash,
               classification, reason_codes[], decision, decision_note}
```

Rules:
- One entry per review-manifest candidate; the generator sorts by
  `solution_key` (deterministic order = activation order).
- `decision` ∈ {`approve`, `defer`, `reject`}. `defer`/`reject` entries carry
  the specific blocker/rationale in `decision_note` and cause NO database
  write (the solution stays `draft`; REQ-012-010 counts them as deferred with
  reasons).
- D-012-08 mapping encoded by the generator (not by judgment at run time):
  - `activatable` (EL-OK) → `approve`;
  - `review_required` with W-01/W-06 warning codes only
    (WARN-W01-WITHIN-UNCERTAINTY, WARN-W01-MIXED-SOURCE,
    WARN-W01-UNRESOLVED, WARN-W01-BINARY-HOST, WARN-W06-LOW-QUALITY-TPERI)
    → `approve` with the caveat named in `decision_note` (Hybrid C:
    documented warnings are not exclusion; the warning rows in
    `orbit_scientific_warnings` are preserved untouched);
  - `review_required` with BIND-CIRCUMBINARY-INCOMPLETE → `defer` with the
    blocker recorded (REQ-012-005: no body/barycenter invention).
- P3 never receives `approve` (structurally impossible: P3 rows carry NULL
  elements, the classifier never marks them activatable, and the generator
  refuses to emit `approve` for any candidate it cannot map).

## 2. The gate (REQ-012-004)

Writes require ALL of the following, checked before any write statement
(the authorization refusal itself issues zero statements, mirroring
`OrbitApplyEngine`):

1. **Explicit CLI flag**: `--apply`. Without it the tool is preview-only
   (default dry-run) and exits 0 after printing the plan and identities.
2. **Approved decisions identity**: `--approved-decisions <sha256>` must
   equal the sha256 of the decisions file bytes the tool actually read
   (TOCTOU guard: the operator supplies the identity printed by the preview
   run; a file changed in between refuses). The decisions file must carry
   `status: APPROVED`, `decisions_version: 1`, `assignment: K1007-012`.
3. **Review-manifest match**: the review manifest file (explicit
   `--review-manifest <path>`) must (a) hash to the `review_manifest.sha256`
   recorded in the decisions artifact, (b) recompute to the recorded
   `state_hash` (sha256 over per-candidate
   `solution_key|canonical_hash|classification|reason_codes_csv` lines,
   identical construction to the review tool), and (c) agree candidate-by-
   candidate with the decisions artifact (same `solution_key`,
   `expected_canonical_hash`, `classification`, `reason_codes`; complete
   coverage in both directions). Any mismatch = stale manifest → refuse.
4. **Database identity**: `SELECT DATABASE()` must equal the configured
   development database (`kepler1007`), checked after connect and before the
   engine runs (K1007-012 Phase 1 pattern). Wrong DB → exit 3, no writes.

Environment: `KEPLER_DB_*` only (names reported, values never printed).
Connection: installed HishaFramework MariaDB provider via
`SdkCatalogConnection` — the engine itself never opens connections
(privilege separation, apply-engine pattern).

## 3. Engine design (`src/activation/`)

`OrbitActivationEngine` runs over `catalog::ICatalogConnection` (the narrow
K1007-004 interface), so the whole path is offline-testable with a fake
connection. ONE explicit transaction per activation.

### 3.1 Isolation and locking

- The transaction runs at **READ COMMITTED**, set via the whitelisted
  statement `SET TRANSACTION ISOLATION LEVEL READ COMMITTED` immediately
  before `begin()` (the SDK `TransactionOptions` isolation field is not
  reachable through `ICatalogConnection::begin()`; a one-shot session
  setting is the standard vehicle and auto-resets after the transaction).
  Rationale: every verification read must observe the latest committed
  state so that a concurrent or previous committed activation is reconciled
  (skip), never misread as missing (false conflict).
- The per-candidate serialization point is
  `SELECT … FROM orbit_solutions WHERE solution_key = ? FOR UPDATE`
  (locking read → latest state + row lock held until commit). Unique keys
  (`uq_orbits_body`, `uq_entry_batch_target`, `uq_batch_hash`) are the
  backstop; a duplicate-key error fails the batch closed.

### 3.2 Statement guard (fail-closed whitelist)

Allowed: the exact `SET TRANSACTION …` statement; `SELECT` from
`orbit_solutions`, `celestial_bodies`, `orbits`, `orbit_apply_batches`,
`orbit_apply_entries`, `generation_runs`; `INSERT INTO orbits`,
`orbit_apply_batches` (upsert shape), `orbit_apply_entries`; `UPDATE
orbit_solutions` (lifecycle transition, guarded shape) and `UPDATE
orbit_apply_batches` (state transition only). Everything else — including
ANY write to `catalog_observations`, `catalog_sources`,
`orbit_element_provenance`, `orbit_scientific_warnings`,
`celestial_bodies`, `generation_runs`, and any DELETE/DDL/REPLACE — is
refused. NASA observations and the scientific warning/provenance layers are
write-immutable through this path (REQ-012-004). Tests audit the statement
log.

### 3.3 Transaction flow

1. Authorization gate (Section 2) — refusal before connection use.
2. `SET TRANSACTION ISOLATION LEVEL READ COMMITTED`; `begin()`.
3. Resolve the generation run by the decisions artifact's target triple
   `(generator_key, generator_version, seed)`; absent → fail closed ("run
   the universe-populate importer/replay first"). The run row is never
   created or modified here.
4. Resolve the batch row:
   - `SELECT batch_id, manifest_hash FROM orbit_apply_batches WHERE
     batch_hash = ?` — found with the SAME `manifest_hash` (sha256 of the
     decisions file bytes) → recovery/idempotent mode; found with a
     DIFFERENT `manifest_hash` → CONFLICT (tamper/drift), rollback;
   - absent → `INSERT … ON DUPLICATE KEY UPDATE batch_id = batch_id`
     (concurrency-safe no-op upsert), then re-read and verify the recorded
     `manifest_hash` (a concurrently committed different-manifest row is a
     CONFLICT).
5. Per approved candidate, in decisions-file order (sorted `solution_key`):
   a. Lock + read the solution row (`FOR UPDATE`): `solution_id`,
      `lifecycle_status`, `canonical_hash`, `applied_body_id`,
      `dominant_observation_id`, the six elements, `epoch_game_us`,
      `mu_m3_s2`, `mu_source`. Zero rows → fail closed (decision references
      a missing solution); more than one → CONFLICT (ambiguous key).
   b. Resolve binding (REQ-012-005): planet body = the unique
      `celestial_bodies` row with `local_designation = subject_key` AND
      `type_key = 'planet'` (zero → fail closed "unbound subject"; many →
      CONFLICT "ambiguous binding"). Parent = the system's star aggregate:
      exactly one star → that `body_id`; zero or many → CONFLICT
      (BIND-AMBIGUOUS / no host star; barycenter support is a future step,
      never invented). `orbit_solutions.system_id` is NULL for all current
      drafts and is NOT used for binding (reconciled through
      `celestial_bodies`, per REQ-012-005).
   c. Branch on `lifecycle_status`:
      - **`draft`** (activation path):
        - `canonical_hash` ≠ expected → CONFLICT (stale manifest);
        - validate the physical element set explicitly (all non-NULL,
          finite, `0 < a`, `0 ≤ e < 1`, `0 ≤ i ≤ 180`, `0 ≤ Ω < 360`,
          `0 ≤ ω < 360`, `0 ≤ M0 < 360`, `epoch ≥ 0`, `mu > 0`, `mu_source`
          in the shared V003/V004 vocabulary) — fail closed with a
          candidate-specific diagnostic rather than relying on DB CHECK
          errors; P3 rows (NULL elements) can never pass;
        - existing `orbits` row for the resolved `body_id` → CONFLICT
          (orphan/manual orbit; never overwritten);
        - INSERT the orbit row (mapping, Section 4);
        - `UPDATE orbit_solutions SET lifecycle_status = 'applied',
          applied_body_id = ? WHERE solution_id = ? AND
          lifecycle_status = 'draft' AND canonical_hash = ?` — the row is
          locked since step 5a, so this deterministically matches exactly
          the one row; execute failure → fail closed;
        - sanity re-read: `lifecycle_status = 'applied'` AND
          `applied_body_id` = resolved body (anomaly → fail closed);
        - write the two ledger entries (Section 5).
      - **`applied`** (idempotent/reconciliation path):
        - `applied_body_id` ≠ resolved body → CONFLICT (binding drift);
        - `canonical_hash` ≠ expected → CONFLICT (stale manifest);
        - the `orbits` row must exist and its content must equal the
          expected mapping exactly (elements, epoch, mu, mu_source,
          provenance, derived observation) → otherwise CONFLICT
          (manual tamper / divergence), rollback;
        - both ledger entries for this batch must exist with matching
          `entry_hash` → otherwise CONFLICT (ledger divergence), rollback;
        - count as `already_applied` (skip); no writes.
      - **`reviewed` / `approved` / `superseded` / `rejected`** → CONFLICT
        (manual/review lifecycle conflict, REQ-012-004), rollback. Never
        overwritten.
6. Batch state transition: `UPDATE orbit_apply_batches SET state =
   'committed' WHERE batch_id = ?` (inside the transaction).
7. `commit()`. ANY failure ⇒ `rollback()`, diagnostic report, zero partial
   state (K1007-011 caveat: if the explicit rollback itself fails under a
   connection error, the failure is reported and the connection close is
   relied on as the backstop).

Deferred/rejected candidates: no statements touch their solutions; they are
counted and reported with their `decision_note` (the recorded blocker).

### 3.4 Concurrency

Two concurrent activations of the same decisions file on thread-bound
connections: the batch upsert and the per-candidate `FOR UPDATE` serialize
them; the loser observes `applied` + matching orbit + matching ledger and
commits as an all-skip no-op. Both runs exit success; exactly one orbit set
exists. Unique keys remain the hard backstop if locking ever degrades.

## 4. Solution → orbit mapping (REQ-012-005)

| `orbits` column | Source | Notes |
|---|---|---|
| `body_id` | resolved planet `body_id` | unique `local_designation` + `type_key='planet'` binding |
| `parent_body_id` | resolved star `body_id` | single-star systems only; `body_id <> parent_body_id` holds |
| `semi_major_axis_m`, `eccentricity`, `inclination_deg`, `lon_asc_node_deg`, `arg_periapsis_deg`, `mean_anomaly_at_epoch_deg`, `epoch_game_us` | solution pass-through, bit-exact | no re-interpretation; sky-vs-system-plane honesty stays in `orbit_element_provenance.reference_frame` (untouched) |
| `mu_m3_s2`, `mu_source` | solution pass-through | shared V003/V004 ENUM vocabulary; current data: 180× `derived_from_relative_orbit`, 33× `derived_from_parent_mass` |
| `orbit_provenance` | constant `catalog_derived` | every approved draft is a P1_derived solution derived from NASA catalog observations; per-element honesty (observed/derived/generated) lives in `orbit_element_provenance` and is never flattened away by this column |
| `derived_from_observation_id` | `dominant_observation_id` pass-through | NULL for all 213 current drafts → stays NULL; no observation is invented |
| `epoch_game_us` | solution pass-through | current data: 0 (game-time epoch); epoch assumptions preserved, not adjusted |

Frame rule (OD-3, K1007-008): observed sky inclination is NEVER
reinterpreted as a synthetic system-plane orientation to force activation.

## 5. Ledger (V008 — no new migration; D-012-03 confirmed)

- Batch: `orbit_apply_batches` row with
  `batch_hash = sha256("k1007-activation-v1\n" + <decisions file bytes>)`,
  `manifest_hash = sha256(<decisions file bytes>)`,
  `generation_run_id` = the resolved universe-populate run, state
  `writing` → `committed`. `batch_hash` UNIQUE; a reused hash with a
  different decisions file is a CONFLICT.
- Entries per activated orbit (target kinds `orbit` and `solution`, both
  present in the V008 ENUM):
  - `target_kind='solution'`, `target_key = subject_key`,
    `entry_hash = sha256(canonical text: solution_key|canonical_hash|
    applied_body_id|applied)`;
  - `target_kind='orbit'`, `target_key = subject_key`,
    `entry_hash = sha256(canonical text: body_id|parent_body_id|elements|
    epoch|mu|mu_source|catalog_derived|derived_observation_id)`;
  - state `written`; deterministic content identities (toolchain-scoped
    audit hashes, distinct from the scientific `canonical_hash`).
- Deferred candidates produce NO ledger entries (their blocker lives in the
  decisions artifact and the activation report).

Migration confirmation (D-012-03): V004 `lifecycle_status` ENUM already
includes `applied`, `applied_body_id` exists, and V008 `target_kind`
already includes `'orbit'`/`'solution'`. Activation requires NO new
migration; V001–V008 checksums are untouched.

## 6. CLI vehicle (`kepler1007-orbit-activate`)

```
kepler1007-orbit-activate --decisions <path> --review-manifest <path>
    [--apply --approved-decisions <sha256>]
```

- Default: preview (dry-run). Prints the decisions/manifest identities
  (sha256s, `state_hash` pin, recomputed state hash), the approve/defer/
  reject counts, and — with `--apply` absent — explicitly activates nothing.
- With `--apply`: the full gate (Section 2) then the engine transaction.
- Exit codes: 0 success (committed, idempotent no-op, or preview);
  2 usage; 3 environment/identity/input failure; 4 authorization/gate
  refusal; 5 conflict (rolled back); 6 statement/transaction failure
  (rolled back).
- Diagnostics never contain credentials or env values (K1007-002/003
  pattern).

## 7. Expected outcome for this milestone

- Decisions artifact: 213 candidates — 211 `approve` (190 activatable + 21
  warning-only with recorded caveats), 2 `defer` (BEBOP-4 AB b,
  2MASS J01033563-5515561 AB b; blocker BIND-CIRCUMBINARY-INCOMPLETE).
- Post-activation DB state: 211 `orbits` rows; 211 solutions `applied`
  (with `applied_body_id`); 2 solutions remain `draft` (deferred, blockers
  recorded); 1 activation batch (`committed`) with 422 ledger entries;
  `catalog_observations` (7679), `orbit_element_provenance` (1704),
  `orbit_scientific_warnings` (22) byte-identical (immutability verified by
  hash before/after).
- Repeat activation: all-skip no-op, exit 0, state unchanged.
- Any conflict/stale/rollback scenario: zero partial `orbits`.

## 8. Verification hooks

The engine exposes `statements_executed()` (ordered SQL audit log) for the
test suite; the fake-connection tests (REQ-012-007) exercise: gate refusal
(0 statements), stale hash, absent authorization, wrong lifecycle, manual
conflict, orphan orbit, repeated activation, rollback at every write
boundary (fault injection), ambiguous/unbound binding, P3/NULL-element
refusal, and the NASA-immutability statement audit. Live-DB tests on
`kepler1007` cover the real transaction, concurrency (thread-bound
connections), NASA immutability hashes, wrong-DB refusal, and the two-clean-
rebuild replay (REQ-012-008).