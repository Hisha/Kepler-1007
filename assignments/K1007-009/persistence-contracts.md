# K1007-009 — Persistence model and provenance contracts (REQ-009-004)

Design-only. No table here is created by this assignment; every DDL appears
as **non-executed proposed text** (also in `migration-proposal.md`). The
contract is specified against the **actual** schema (quoted in
`current-state-inventory.md` §1) and the **actual** DTOs
(`src/generation/completion.hpp`, `eligibility.hpp`, K1007-007
`contracts.md`).

## 1. Design principles

1. **The existing `orbits` table is the applied-state game table and is not
   repurposed.** It keeps one row per body, all elements NOT NULL, the coarse
   `orbit_provenance` ENUM and the single `derived_from_observation_id` FK
   (R-CMP-PROV interim model). New persistence lives in an append-only
   **solution/draft layer** that becomes `orbits` only through an owner-gated
   apply step (§13). This preserves K1007-003 store semantics and the
   importer's never-touch-`orbits` policy (D-ORBITS) until an owner approves
   otherwise.
2. **Immutability with explicit supersession.** Solution rows are never
   updated in place except the lifecycle status column (§9); a changed
   snapshot, config, seed, or policy produces a **new** solution row with a
   `supersedes_solution_id` link (REQ-009-006d).
3. **Preservation layer untouched.** `catalog_observations` /
   `catalog_sources` remain INSERT-only (K1007-004 importer policy); no
   proposed table may UPDATE or DELETE them.
4. **Determinism is the identity.** The existing canonical-text contract
   (`src/generation/canonical.hpp`, K1007-007 contracts §4.5 — "the future
   store layer's write contract") is the basis for content-addressed
   idempotence (§14).
5. **Synthetic values never masquerade as measurements.** Frame tags and
   provenance classes are recorded per element with shape CHECKs; Ω/ω of
   completions are `unspecified-completion`, never sky-frame observations
   (K1007-008 ref-frame §2).

## 2. Proposed table set (overview)

| Table | Purpose | Migration (proposal) |
|---|---|---|
| `orbit_solutions` | One immutable row per (generation run, observed planet): the selected policy-C rung, coherence status, the full element set, dominant-observation link, lifecycle status, supersession chain | V004 |
| `orbit_element_provenance` | Per-element observed/derived/estimated/generated records, frames, formulas, uncertainties, reproducible inputs | V005 |
| `orbit_scientific_warnings` | Warning code, severity, inputs, reproducible diagnostic values per solution | V006 |
| `catalog_eligibility` | Durable per-run eligibility/exclusion decisions with basis hash (revised K1007-006 §6.4) | V007 |
| `orbit_apply_batches` + `orbit_apply_entries` | Owner-gated apply ledger: batch identity, per-target write/verify state, partial-failure recovery | V008 |
| (future phase) `asteroid` seed + `belt_members` | Restated K1007-006 §6.1/§6.2; only when the asteroid phase is approved | V009 (deferred) |

No change is proposed to `orbits`, `celestial_bodies`, `systems`,
`catalog_observations`, `catalog_sources`, `generation_runs`,
`body_provenance`, or `simulation_clock` (consistent with K1007-006 §6.5).

## 3. Persisted element sets, reference frame, and epoch (`orbit_solutions`)

One row = one planet's orbital solution produced by one generation run.

Key columns (full dictionary in §12):

- `solution_id` PK; `generation_run_id` FK → `generation_runs` NOT NULL
  (every solution belongs to a run: seed/config/algorithm identity live in
  the run row — §6);
- `system_id` FK → `systems` NULL (NULL while the planet is not yet bound to
  an internal system row; the external identity below is the durable key);
- `source_id` FK → `catalog_sources` NOT NULL (which NASA release);
- `subject_key` VARCHAR(128) ascii_bin NOT NULL — the catalog identity
  (`pl_name`, ascii-checked by K1007-004 selection);
- `solution_key` VARCHAR(255) ascii_bin NOT NULL — the coherence identity
  (§5): today the composite row identity; future per-solution sources use
  the reflink-derived solution id;
- `coherence_status` ENUM('coherent','mixed_source','incomplete') NOT NULL;
- `selected_rung` ENUM('P0_observed','P1_derived','P2_fallback','P3_deferred')
  NOT NULL (`hybrid-observation-policy.md` §3);
- element columns, NULL for P3-deferred rows (no fabricated values):
  `semi_major_axis_m` DOUBLE NULL CHECK > 0; `eccentricity` DOUBLE NULL
  CHECK 0 ≤ e < 1; `inclination_deg` DOUBLE NULL CHECK 0 ≤ i ≤ 180;
  `lon_asc_node_deg`, `arg_periapsis_deg`, `mean_anomaly_at_epoch_deg`
  DOUBLE NULL CHECK [0,360); `epoch_game_us` BIGINT NULL CHECK ≥ 0;
  `mu_m3_s2` DOUBLE NULL CHECK > 0; `mu_source` ENUM (same five values as
  `orbits.mu_source` — one vocabulary, no new enum);
- `dominant_observation_id` FK → `catalog_observations` NULL
  (`ON DELETE SET NULL`, R-CMP-REC binding point);
- `canonical_hash` CHAR(64) ascii_bin NOT NULL — sha256 of the draft's
  canonical text (determinism/idempotence anchor, §14);
- `supersedes_solution_id` BIGINT UNSIGNED NULL self-FK
  (`ON DELETE SET NULL`);
- `lifecycle_status` ENUM('draft','reviewed','approved','applied','superseded',
  'rejected') NOT NULL DEFAULT 'draft' (§9);
- `applied_body_id` BIGINT UNSIGNED NULL (set by the apply step; FK →
  `celestial_bodies` NULL `ON DELETE SET NULL`) — links the solution to the
  `orbits` row it produced, without making `orbits` the draft carrier;
- `created_at` DATETIME(6).

Keys/indexes: `UNIQUE uq_sol_run_subject (generation_run_id, subject_key)`
(deterministic identity per run); `KEY idx_sol_system (system_id)`;
`KEY idx_sol_lifecycle (lifecycle_status)`; `KEY idx_sol_supersedes
(supersedes_solution_id)`; `UNIQUE uq_sol_canonical (canonical_hash,
generation_run_id)` is deliberately **not** unique — two planets in one run
share a hash only if inputs are identical, which identity keys already
forbid; uniqueness lives in the run+subject key.

**Frame/epoch semantics**: the element columns carry no frame information —
frames live per element in `orbit_element_provenance` (§4), because one row
legally mixes frames (observed sky-frame i + generated
unspecified-completion Ω/ω; K1007-008 ref-frame §1.3). `epoch_game_us`
follows the exact K1007-008 convention (§`frame-epoch-compatibility.md`):
0 for all current drafts; anchor E0 = 2450000.0 BJD is config, not stored
here.

## 4. Per-element provenance (`orbit_element_provenance`, refined)

Refines the K1007-006 schema-review §6.3 proposal. Differences are analyzed
in §10; key refinements:

- **Keyed by `solution_id`, not `orbit_id`** — drafts exist before any
  `orbits` row exists (the apply step creates it). Shape otherwise identical.
- `reference_frame` ENUM **extended with `'n/a'`** — the actual DTO emits
  `NotApplicable` for scalar elements (a, e, M0, epoch, μ)
  (`completion.hpp:39`, K1007-008 ref-frame §2); the §6.3 enum
  ('sky','system_plane','unspecified-completion') cannot represent them
  (mismatch M1, `frame-epoch-compatibility.md` §8).
- `source_observation_key` VARCHAR(255) NULL added alongside
  `source_observation_id` (the DTO carries string keys pre-binding; the id
  column is the durable FK once observations are imported).
- `inputs_json` LONGTEXT NULL with `json_valid` CHECK — reproducible inputs
  of derived/estimated rows (observation ids + exact input values), closing
  the "reproducible diagnostic values" requirement (REQ-009-004).
- Shape CHECKs preserved exactly (observed ⇒ source; derived ⇒ formula;
  generated/estimated ⇒ neither), matching the constructor checks at
  `completion.hpp:69-78`.
- Optional strictness (owner choice, see OD-5): `CHECK (reference_frame =
  'sky' ⇒ element_key = 'inclination_deg')` — structurally forbids any
  future "measured sky Ω" until the enum/design is consciously extended.
  Tradeoff: blocks a legitimately new data type; recommended **yes** for
  honesty-by-construction, reversible by migration if ever needed.

Columns: `solution_id` FK → `orbit_solutions` `ON DELETE CASCADE`;
`element_key` ENUM — the eight `kElementKeys` tokens, verified identical to
the §6.3 ENUM and to `completion.hpp:46-51`
(`semi_major_axis_m, eccentricity, inclination_deg, lon_asc_node_deg,
arg_periapsis_deg, mean_anomaly_at_epoch_deg, epoch_game_us, mu_m3_s2`);
`provenance_class` ENUM('observed','derived','estimated','generated');
`formula_id` VARCHAR(64) NULL; `assumption_note` VARCHAR(255) NULL;
`uncertainty_double` DOUBLE NULL; `uncertainty_kind` VARCHAR(32) NULL
(free string, matching the DTO; the `catalog_observations.uncertainty_kind`
ENUM is not reused because derived uncertainties have kinds not in that
ENUM). `PRIMARY KEY (solution_id, element_key)` — exactly eight rows per
completed solution (one per element; `contracts.md` §4.1 "elements[8]").

## 5. Immutable observation references and solution identity

- References to NASA originals are **FK-only**:
  `orbit_solutions.dominant_observation_id`,
  `orbit_element_provenance.source_observation_id`, and warning inputs —
  all `ON DELETE SET NULL` and never writable by the apply path. The
  observations themselves remain immutable (`catalog_observations` has no
  UPDATE path anywhere in the codebase today; the importer is INSERT-only —
  `importer.hpp` header).
- **Solution identity** (COH-2 of the policy): `solution_key` is the
  deterministic string that names the orbit solution a set of values came
  from. Current snapshot: the pscomppars composite row identity
  (`hostname`/`pl_name` + source release), because one row is one composite
  solution. When per-reference solutions are ingested (future), the key is
  the reflink-derived solution id; mixed-source detection (policy §5)
  compares solution_keys of the a/P/Tperi observations. The column exists
  now so the detector has a place to record **which** solutions conflicted
  (warning W-01/W-02 inputs).
- Conflicting candidates are retained: every conflicting observation stays
  in `catalog_observations`; the conflict is recorded as a warning with both
  observation ids in `inputs_json` (policy §4).

## 6. Generation seed / config / algorithm / version / snapshot identity

No new run table: `generation_runs` already provides
`UNIQUE (generator_key, generator_version, seed)` + `parameters` JSON
(`ck_gen_params_json`). The contract requires the apply/draft tool to write
into `parameters` (JSON, validated by the existing CHECK):

- `algorithm_version` (today `0.1.0` per K1007-007 run_context);
- `config_identity` — the `config_identity()` sha256 of canonical config
  text (`config.hpp`), so any policy/knob change is a different run by
  construction;
- `snapshot_gz_sha256` + `snapshot_bytes` + `catalog_version` — the pinned
  snapshot identity (sidecar pins; `evidence/preflight.md` §4). Storing the
  hash in run parameters avoids an ALTER of `catalog_sources` (which holds
  imported, referenced rows); tradeoff: hash is not a first-class column —
  recorded as risk RK-3 (`final-report.md` §6).

`orbit_solutions.generation_run_id` therefore transitively pins
seed + config + algorithm + snapshot for every element set, and
`orbit_element_provenance` inherits it through the solution (no duplication —
same design property as K1007-006 §6.3).

## 7. Eligibility and exclusion reasons (`catalog_eligibility`, revised)

K1007-006 §6.4 proposed `PRIMARY KEY (system_id)` with a NOT NULL FK to
`systems`. Two conflicts with actual conditions:

1. **Eligibility is evaluated on hostnames before internal systems exist**
   (K1007-007 `EligibilityRecord.hostname` is the identity; the preview/
   generation pipeline never creates `systems` rows). A NOT NULL
   `system_id` FK cannot represent the current 99 eligible + 2 excluded
   decisions.
2. **One row per system cannot retain per-run history** (REQ-009-006d:
   snapshot/policy changes must produce reviewable revisions, not silent
   replacement).

Revision: `eligibility_id` PK; `hostname` VARCHAR(128) ascii_bin NOT NULL
(the evaluated identity); `system_id` FK NULL `ON DELETE SET NULL` (bound
when the system row exists); `decision` ENUM('eligible','excluded');
`reason_code` VARCHAR(64) NULL (the seven stable codes of K1007-007
contracts §3.3); `reason_detail` VARCHAR(255) NULL; `basis_hash` CHAR(64)
NOT NULL (sha256 of canonical basis text — the `EligibilityRecord` field);
`generation_run_id` FK NOT NULL (every evaluation belongs to a run);
`policy_version` VARCHAR(32) NOT NULL; `created_at`.
`UNIQUE uq_elig_run_hostname (generation_run_id, hostname)` — deterministic
per-run decisions; history across runs by run ordering. Shape CHECK:
`decision = 'excluded' ⇒ reason_code IS NOT NULL`. Exclusion never deletes
or modifies anything (R-ELIG-02); the first rows would be the two known
mass-less hosts with `host_mass_unavailable` (K1007-008).

## 8. Scientific warnings (`orbit_scientific_warnings`)

REQ-009-004 requires warning codes, severity, inputs, and reproducible
diagnostic values. Proposed columns:

- `warning_id` PK; `solution_id` FK → `orbit_solutions` `ON DELETE CASCADE`
  (warnings belong to a solution; eligibility warnings belong to
  `catalog_eligibility.reason_code` instead — no duplication);
- `warning_code` VARCHAR(64) NOT NULL — the stable W-codes
  (`hybrid-observation-policy.md` §7);
- `severity` ENUM('info','warn','error') NOT NULL;
- `inputs_summary` VARCHAR(512) NULL — deterministic human-readable inputs
  (planet identity, conflicting property keys);
- `diagnostics_json` LONGTEXT NULL `json_valid` — reproducible numeric
  diagnostics: for W-01 the exact flag payload already emitted today
  (`relative_difference`, `tolerance`, σ-band class, both μ estimates); for
  W-06 the σ and P; these are the values a reviewer re-computes to verify;
- `created_at`.
- `UNIQUE uq_warn_solution_code (solution_id, warning_code)` — one warning
  record per code per solution; multiple instances of the same code (e.g.
  several conflicting candidates) are enumerated inside `diagnostics_json`.
- `KEY idx_warn_code (warning_code)`.

The existing flag strings (e.g. `mu_crosscheck_mismatch: relative difference
0.2482352921056694 exceeds tolerance 0.1 (values preserved)`) are preserved
verbatim inside `diagnostics_json`/`inputs_summary` — no reformatting that
would break the K1007-008 audit trail.

## 9. Lifecycle and traceability

`orbit_solutions.lifecycle_status`:

| Status | Meaning | Transitions |
|---|---|---|
| `draft` | Computed by a run; not yet reviewed | → reviewed / rejected |
| `reviewed` | Owner/science review recorded (who/when in the review artifact, not in-table free text) | → approved / draft (re-open) |
| `approved` | Owner-approved for application | → applied |
| `applied` | Apply step wrote bodies/orbits; `applied_body_id` set | terminal for this row |
| `superseded` | A newer approved solution replaces it after application | → terminal; row retained |
| `rejected` | Explicitly not pursued (e.g. P3-deferred kept for audit, or review veto) | terminal |

Traceability chain per planet:
`catalog_observations` (immutable) → `orbit_solutions` (run + rung +
coherence + canonical hash) → `orbit_element_provenance` (per element) →
`orbit_scientific_warnings` → apply ledger (`orbit_apply_batches`/
`orbit_apply_entries`) → `celestial_bodies`/`orbits` (applied state, linked
by `applied_body_id`). Supersession chain via `supersedes_solution_id`
makes "what changed since the last applied version" a query, not a diff of
files.

**Protection rule:** the apply path may transition statuses only along the
table above, only under the owner gate (§13), and only via single-column
UPDATEs of `lifecycle_status`/`applied_body_id`. It may never UPDATE element
values, provenance rows, warnings, eligibility rows, or any observation.
Rows in `reviewed`/`approved`/`applied` state are never overwritten by a
re-run: a re-run produces a **new draft** row and a conflict report
(REQ-009-006c).

## 10. Analysis of the K1007-006 §6.2/§6.3/§6.4 proposals against actual schema

### 10.1 `orbit_element_provenance` (§6.3)

| Aspect | K1007-006 proposal | Actual-schema finding | Resolution here |
|---|---|---|---|
| Key/FK | `orbit_id` FK → `orbits` CASCADE | Drafts exist before `orbits` rows (D-ORBITS: importer never writes orbits; apply step would create them) — a solution keyed by `orbit_id` cannot exist pre-apply | Re-keyed to `solution_id`; post-apply linkage via `orbit_solutions.applied_body_id` |
| `element_key` ENUM | 8 tokens | **Identical** to `kElementKeys` (`completion.hpp:46-51`) and to `orbits` column names — verified token-by-token | Unchanged |
| `provenance_class` ENUM | observed/derived/estimated/generated | Matches DTO `ProvenanceClass` exactly | Unchanged |
| `reference_frame` ENUM | sky/system_plane/unspecified-completion | **DTO also emits `n/a`** (NotApplicable for scalar elements — `completion.hpp:39`, K1007-008 ref-frame §2); enum cannot represent them | Extended with `'n/a'` (mismatch M1) |
| Source reference | `source_observation_id` FK only | DTO carries string `source_observation_key` pre-binding; observations may not be imported when drafts are computed | Both columns; shape CHECK relaxed to "observed ⇒ at least one present" |
| Derived inputs | not modeled | REQ-009-004 requires reproducible diagnostic inputs | `inputs_json` added (json_valid CHECK, same discipline as `generation_runs.parameters`) |
| Shape CHECKs | observed⇒source; derived⇒formula; generated⇒neither | Match `ElementProvenance::valid_shape()` (`completion.hpp:69-78`) | Preserved; optional sky-i strictness added as owner choice OD-5 |
| Run linkage | inherited via `body_provenance` | `body_provenance` is per **body** and only exists post-apply | Inherited via `orbit_solutions.generation_run_id` instead |

### 10.2 `catalog_eligibility` (§6.4)

| Aspect | K1007-006 proposal | Actual-schema finding | Resolution here |
|---|---|---|---|
| PK | `(system_id)` | Latest-decision-only; no per-run history; hostname-evaluated decisions have no system_id yet (K1007-007 records are hostname-keyed) | `eligibility_id` PK + `uq(run_id, hostname)`; nullable `system_id` FK (§7) |
| `basis_hash` | CHAR(64) NOT NULL | Matches `EligibilityRecord.basis_hash` shape | Unchanged |
| `generation_run_id` | NULL allowed | Every evaluation belongs to a run; NULL weakens the unique key (MySQL UNIQUE allows duplicate NULLs) | NOT NULL |
| reason codes | example only | Seven stable codes exist and are tested (K1007-007 §3.3) | Vocabulary fixed to those codes |
| Effect on data | "never modifies celestial_bodies or catalog_observations" | Consistent with importer policy | Unchanged |

### 10.3 `belt_members` (§6.2)

No conflict with the actual schema: both FKs target `celestial_bodies`,
`ck_bm_slot` enforces 0–49, PK direction + unique slot give
one-belt-per-asteroid. Prerequisite chain verified: the `asteroid`
`body_types` seed (FK `fk_bodies_type` is RESTRICT) must exist first, and
the R1 matrix extension in `orbit_rules` is a paired **code** change
(K1007-006 §6.1). Deferred to the future asteroid phase (V009, §11); not
part of the observed-orbit persistence slice.

## 11. Future asteroid support (design only, no generation now)

- `orbit_solutions` is generic: `subject_key` is the catalog/designation
  identity; for future asteroids it carries the internal generated
  designation. `selected_rung` for generated bodies would be a generated
  class (P2-style or a future P-gen rung — owner decision at that phase).
- Element columns, provenance, warnings, and apply ledger need **no change**
  for individual asteroid Keplerian orbits: each asteroid = one solution
  row + one provenance set + (on apply) one `celestial_bodies` row + one
  generic `orbits` row.
- Membership rides on K1007-006 §6.2 `belt_members` (body-id links, survives
  belt motion) + the `asteroid` seed; enforcement of ≤ 50/belt stays
  planner + `ck_bm_slot`.
- Explicitly **not** designed here: belt generation rules, asteroid mass/
  radius distributions, collision/cleanup — future assignment scope.

## 12. Data dictionary (required/optional, units, nullability, uniqueness, RI, indexes)

Units: SI throughout for elements (`_m`, `_deg`, `_us`, `m3_s2`) — identical
to `orbits` column naming so no unit reinterpretation occurs at apply time.
"Req" = NOT NULL, "Opt" = NULL. All tables `ENGINE=InnoDB`, utf8mb4 default
except ascii_bin identity columns (repo convention).

### 12.1 `orbit_solutions`

| Column | Type | Req/Opt | Null/Check/Unit | Key/RI |
|---|---|---|---|---|
| solution_id | BIGINT UNSIGNED AI | Req | PK | — |
| generation_run_id | BIGINT UNSIGNED | Req | FK generation_runs RESTRICT | idx |
| system_id | BIGINT UNSIGNED | Opt | FK systems CASCADE | idx_sol_system |
| source_id | BIGINT UNSIGNED | Req | FK catalog_sources RESTRICT | — |
| subject_key | VARCHAR(128) ascii_bin | Req | catalog pl_name identity | uq_sol_run_subject |
| solution_key | VARCHAR(255) ascii_bin | Req | coherence identity (§5) | — |
| coherence_status | ENUM(coherent, mixed_source, incomplete) | Req | — | — |
| selected_rung | ENUM(P0_observed, P1_derived, P2_fallback, P3_deferred) | Req | — | — |
| semi_major_axis_m | DOUBLE | Opt (Req iff rung≠P3) | CHECK > 0, metres | — |
| eccentricity | DOUBLE | Opt | CHECK 0 ≤ e < 1, dimensionless | — |
| inclination_deg | DOUBLE | Opt | CHECK 0–180, degrees, **frame in provenance** | — |
| lon_asc_node_deg / arg_periapsis_deg / mean_anomaly_at_epoch_deg | DOUBLE | Opt | CHECK [0,360), degrees | — |
| epoch_game_us | BIGINT | Opt | CHECK ≥ 0, µs since E0 | — |
| mu_m3_s2 | DOUBLE | Opt | CHECK > 0, m³/s² | — |
| mu_source | ENUM(5 values as orbits) | Opt (Req iff mu present) | same vocabulary as `orbits.mu_source` | — |
| dominant_observation_id | BIGINT UNSIGNED | Opt | FK catalog_observations SET NULL | idx |
| canonical_hash | CHAR(64) ascii_bin | Req | sha256 canonical draft text | — |
| supersedes_solution_id | BIGINT UNSIGNED | Opt | self-FK SET NULL | idx_sol_supersedes |
| lifecycle_status | ENUM(draft, reviewed, approved, applied, superseded, rejected) | Req, default draft | — | idx_sol_lifecycle |
| applied_body_id | BIGINT UNSIGNED | Opt | FK celestial_bodies SET NULL | — |
| created_at | DATETIME(6) | Req | default | — |

### 12.2 `orbit_element_provenance`

| Column | Type | Req/Opt | Notes |
|---|---|---|---|
| solution_id | BIGINT UNSIGNED | Req | FK orbit_solutions CASCADE; PK part |
| element_key | ENUM(8 kElementKeys) | Req | PK part |
| provenance_class | ENUM(observed, derived, estimated, generated) | Req | — |
| source_observation_id | BIGINT UNSIGNED | Opt | FK catalog_observations SET NULL; required-shape when observed (with key) |
| source_observation_key | VARCHAR(255) ascii | Opt | pre-binding identity |
| formula_id | VARCHAR(64) | Opt | required when derived (e.g. `R-CMP-A2`, `R-CMP-M0-1`) |
| reference_frame | ENUM(n/a, sky, system_plane, unspecified-completion) | Req | never sky except inclination_deg (OD-5) |
| assumption_note | VARCHAR(255) | Opt | e.g. canonical ω=0 note |
| uncertainty_double | DOUBLE | Opt | same unit as element |
| uncertainty_kind | VARCHAR(32) | Opt | — |
| inputs_json | LONGTEXT | Opt | json_valid CHECK; derived/estimated inputs |
| created_at | DATETIME(6) | Req | — |

### 12.3 `orbit_scientific_warnings`, `catalog_eligibility`, `orbit_apply_batches`, `orbit_apply_entries`

Columns as specified in §8, §7, §15; all Req/Opt marked there. Apply ledger
entries carry `target_kind` ENUM('body','orbit','provenance','warning',
'eligibility'), `target_key` (deterministic logical key), `state`
ENUM('pending','written','verified','failed'), `error_text` VARCHAR(255)
NULL, `entry_hash` CHAR(64).

### 12.4 Illustrative record shapes — **ILLUSTRATIVE, not executed, not from any DB**

Kepler-1007 b solution (values from K1007-008 evidence; JSON shape is a
proposal illustration):

```json
{
  "_illustrative": true,
  "orbit_solutions": {
    "subject_key": "Kepler-1007 b",
    "solution_key": "pscomppars:k1007-004:Kepler-1007 b",
    "coherence_status": "mixed_source",
    "selected_rung": "P0_observed",
    "semi_major_axis_m": 0.0294,
    "eccentricity": 0.0,
    "inclination_deg": 89.94,
    "epoch_game_us": 0,
    "mu_m3_s2": 7.2834028426e19,
    "mu_source": "derived_from_relative_orbit",
    "lifecycle_status": "draft",
    "canonical_hash": "<sha256 of canonical draft text>"
  },
  "orbit_element_provenance": [
    {"element_key": "inclination_deg", "provenance_class": "observed",
     "source_observation_key": "Kepler-1007 b|pl_orbincl",
     "reference_frame": "sky",
     "assumption_note": "sky-frame observable, verbatim; never reinterpreted as system-plane"},
    {"element_key": "eccentricity", "provenance_class": "observed",
     "source_observation_key": "Kepler-1007 b|pl_orbeccen",
     "reference_frame": "n/a",
     "assumption_note": "reported e=0 is an observation, not the generated assumption"},
    {"element_key": "mean_anomaly_at_epoch_deg", "provenance_class": "generated",
     "reference_frame": "n/a",
     "assumption_note": "no Tperi reported; seeded uniform draw (R-CMP-M0-2)"}
  ],
  "orbit_scientific_warnings": [
    {"warning_code": "W-01", "severity": "warn",
     "diagnostics_json": {"relative_difference": 0.2482352921056694,
       "tolerance": 0.1, "class": "explainable_catalog_mismatch_mixed_sources",
       "note": "a from KOI-table solution, P from Morton 2016; values preserved"}}
  ]
}
```

(The a value above is a placeholder magnitude for illustration only; the
binding values come from the pinned snapshot through the pure core, never
hand-copied.)

## 13. Owner-gated preview → validate → apply workflow (REQ-009-006a)

| Stage | Privilege | Data touched | Gate |
|---|---|---|---|
| 1. Preview | none (offline; today's `kepler1007-orbit-preview` pattern) | snapshot bytes → pure core → text/JSON artifacts | pin verification |
| 2. Validate | none (pure) | canonical draft text; `orbit_rules` R6 re-validation; policy-C rung/coherence recording | all drafts Completed or explicit P3; zero Blocked |
| 3. Apply (proposed future tool) | **privileged DB writer, owner-authorized** | INSERT solution/provenance/warning/eligibility rows; ledger | owner approval of the batch manifest |
| 4. Apply-to-orbits (later phase, separately gated) | privileged | `celestial_bodies` + `orbits` via the K1007-003 locking protocol (`universe_store.hpp`) | owner approval of applied batch |

Transaction boundaries: stage 3 runs in **one explicit transaction** (same
discipline as the importer and universe_store): begin → INSERT batch row →
INSERT solutions/provenance/warnings/eligibility → INSERT ledger entries →
commit. Any failure ⇒ ROLLBACK, zero rows, diagnostic report (no partial
solution layer). DDL never occurs inside apply. Stage 4 additionally locks
affected system/body rows FOR UPDATE ordered (system_id, body_id) and
re-validates the hierarchy with `orbit_rules` before writing (existing
protocol), with SQLSTATE 40001 bounded retry (≤ 3 attempts).

## 14. Idempotence, conflict detection, revision, protection (REQ-009-006b/c/d)

- **Stable identity**: `(generation_run_id, subject_key)` unique;
  `canonical_hash` content-addresses the result. Re-running the identical
  (snapshot, config, seed) produces byte-identical canonical text ⇒ the
  apply tool recognizes identical batches and skips (idempotent no-op,
  ledger records `verified`).
- **Conflict detection**: same `(run_id, subject_key)` with a **different**
  `canonical_hash` ⇒ conflict: the tool refuses to write, reports both
  hashes, requires owner review (this can only happen if a run's parameters
  were reused with different content — a tamper/drift signal).
- **Re-runs with changed inputs**: new snapshot hash, new config identity,
  or new seed ⇒ new `generation_runs` row (unique triple) ⇒ new solution
  rows. Nothing is replaced: when a new solution is approved to replace an
  applied one, the old row's `lifecycle_status` → `superseded` (single
  status UPDATE under the owner gate) and the new row links
  `supersedes_solution_id`. Reviewable revision chain, never silent
  replacement (REQ-009-006d).
- **Protection**: NASA observations INSERT-only (existing importer policy,
  extended contractually to the apply path); `reviewed`/`approved`/`applied`
  solution rows are write-locked except lifecycle transitions (§9); offline
  computation (stages 1–2) has no DB credentials at all — separation of
  offline computation from privileged application (REQ-009-006c).

## 15. Partial-batch detection and recovery (REQ-009-006e)

- Stage 3 is one transaction, so within-stage partiality is impossible
  (commit-or-rollback); the realistic partial states are (a) multi-batch
  applies interrupted between batches, and (b) stage-4 writes interrupted
  after stage-3 commit.
- The **apply ledger** (`orbit_apply_batches`: batch_hash, run_id,
  snapshot pin, manifest hash, state; `orbit_apply_entries`: per-target
  logical key + hash + state) makes both detectable: a recovery run
  recomputes the expected target set from canonical hashes, then
  (i) entry present + hash equal ⇒ skip, (ii) entry absent ⇒ write,
  (iii) entry present + hash different ⇒ conflict, stop, owner review.
- MariaDB limitation, stated not hidden: DDL implicitly commits and the
  migration runner has no automatic rollback (`migration_runner.hpp`), so
  migrations are applied **before** any apply-batch, as separate owner-gated
  operations; a failed migration leaves the documented partial state for
  owner-directed cleanup, exactly as today.

## 16. Gap/risk register (cross-reference)

| ID | Risk/gap | Mitigation | Owner decision |
|---|---|---|---|
| RK-1 | Draft layer duplicates element values that later land in `orbits` (two sources of truth post-apply) | `applied_body_id` link + single apply direction; `orbits` remains authoritative for gameplay reads | none (design property) |
| RK-2 | `canonical_hash` collisions (sha256) | negligible; identity keys already prevent same-run collisions | none |
| RK-3 | Snapshot hash stored in run `parameters` JSON, not a first-class column | json_valid CHECK + documented query pattern; ALTER option deferred | optional future ALTER |
| RK-4 | OD-5 sky-frame CHECK may block future measured node data | reversible by migration; honesty-by-construction recommended | OD-5 |
| RK-5 | Lifecycle status transitions are application-enforced, not DB-enforced (MariaDB lacks transition triggers portably) | apply tool is the only writer; ledger audit; negative tests in `verification-plan.md` | none |
| RK-6 | Eligibility `hostname` vs future non-ascii identities | K1007-004 selection already rejects non-ASCII (R2); ascii_bin column matches | none |