# K1007-008 — Read-only orbit preview CLI contract

Assignment: `assignment.md` (REQ-008-005/006/007; register R018–R028).
Date: 2026-12-15.
Binary: `kepler1007-orbit-preview` (separate CMake target, `src/preview/`).
Schema version: **`k1007-orbit-preview/1`** (embedded in every payload; a
schema change bumps the version string by construction).

This document is the normative contract for the CLI: arguments, exit
statuses, output schema, determinism, and output safety. The scientific
content it reports (frames, epochs, μ semantics) is specified in
`reference-frame-and-epoch.md` and `scientific-audit.md`; the contract
merely renders those results read-only.

---

## 1. Scope and safety model

- The CLI consumes **only** the pure catalog/generation core
  (`src/catalog/` parse+normalize+select, `src/generation/` eligibility+
  completion, `src/db/orbit_rules.cpp` validation) plus the pure seeded
  constants mirrored from `migrations/V001__foundation.sql` (same offline
  pattern as `tests/test_snapshot_generation.cpp:144-163`).
- **No database access of any kind** (no credentials, no connection, no
  SDK DB component linked), **no network**, **no environment-variable
  inputs**, **no write-capable options**. The only side effect is an
  explicitly requested local file (§7). There are no credentials anywhere
  in the tool, hence nothing to redact; payloads contain only
  catalog-derived scientific values and run identity.
- Read-only by default: with no `--output`, the payload goes to stdout and
  nothing is written anywhere.
- The pure-core boundary is intact: the CLI adds no persistence path, no
  companion/additional-body generation, no propagation engine.

## 2. Inputs and pin handling

Exactly one input option is required (both ⇒ usage error, exit 2):

| Option | Mode | Pin | Selection target |
|---|---|---|---|
| `--snapshot PATH` | pinned offline K1007-004 snapshot | **enforced**: file bytes + sha256 must equal the pinned artifact identity (§2.1); mismatch ⇒ exit 3 | 101 systems (pinned) |
| `--fixture PATH` | explicitly supplied offline fixture | not pinned (an explicit fixture is by definition caller-authoritative); the 73-column pscomppars schema is still enforced fail-closed | number of distinct non-empty hostname classes — slot 0 (reserved `Kepler-1007`) + one slot per other class (§2.2) |

### 2.1 Pinned artifact identity (K1007-004, protected)

```
bytes : 15296268
sha256: 0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c
```

These are compile-time constants in `src/preview/preview.hpp`, identical to
the pins already used by `kepler_snapshot_generation_acceptance`. The CLI
hashes the actual file bytes before any parsing and fails closed (exit 3)
with expected-vs-actual on mismatch. The protected artifact is only ever
opened for reading.

### 2.2 Fixture-mode selection target

`select_systems` fails closed when eligible hosts < target − 1
(`selection.cpp:357`). Fixture mode therefore targets every host class
present: `target = 1 + |distinct non-empty hostnames|` (slot 0 remains the
reserved `Kepler-1007`). Consequences, all fail-closed exit 3 with the
selection reason:

- reserved `Kepler-1007` missing or identity-rejected ⇒ failure;
- a class rejected by a selection rule ⇒ `insufficient_eligible_hosts`
  (the fixture is inconsistent with the selection model);
- eligibility (host-mass rule) still excludes hosts independently — an
  excluded host is **selected**, reported in `eligibility.exclusions`, and
  yields no drafts (this is the observable no-placeholder path).

### 2.3 Input contract enforcement

Both modes run `parse_snapshot_csv` with the pinned 73-column header
(`catalog/tap_query.hpp`) and exact field counts; empty input, wrong
header, ragged rows, empty/duplicate `pl_name` are hard errors (exit 3).
Property-level value problems (malformed/out-of-range numbers) are recorded
by normalization as rejections and surface as `malformed` observed-input
states in selection detail (§4.3) — never silently dropped.

## 3. Command-line interface

```
kepler1007-orbit-preview [options]

Input (exactly one required):
  --snapshot PATH    pinned offline K1007-004 snapshot CSV (identity enforced)
  --fixture  PATH    explicit offline fixture CSV (73-column schema enforced)

Selection (at most one; default = bounded summary):
  --system HOSTNAME  preview one host system (eligibility + all its drafts)
  --planet   NAME    preview one planet (must resolve uniquely)

Output:
  --format text|json   payload format (default: text)
  --output PATH        also write the payload to this local file (§7)
  --force              allow overwriting an existing --output file

Run parameters:
  --seed N             uint64 generation seed (default 20261215, pinned)
  --help               usage text, exit 0
```

- **Configuration is the pinned default v1** (`GenerationConfig` defaults:
  generator_key `universe-populate`, algorithm_version `0.1.0`, eligibility
  policy `k1007-elig-v1`, epoch anchor 2450000.0 BJD, μ tolerance 0.10,
  Tperi quality fraction 0.5, v1 inclination bands). No policy knob is
  overridable: thresholds exist to flag catalog inconsistency, and
  REQ-008-002 forbids tuning them to force a passing count. The payload
  reports `config_identity` (sha256 of the canonical config text), so any
  future config change is a different run by construction. The only run
  parameter is the seed.
- Unknown options, missing option values, `--snapshot`+`--fixture`,
  `--system`+`--planet`, non-integer/negative/out-of-range seed, unknown
  `--format`, empty `--output`, `--force` without `--output` ⇒ usage
  error (exit 2) with the offending option named.
- Identifier resolution (exit 2 on any miss, with reason):
  - `--system H`: H not a hostname class in the snapshot ⇒ "unknown
    system"; H present but rejected by a selection rule ⇒ that rejection's
    reason (e.g. `non_ascii_designation`, `identity_collision`; reported
    whether selection otherwise succeeded or failed closed); H a valid
    class beyond the selection budget (pinned mode only) ⇒ "not selected
    (budget)"; H selected ⇒ preview. A selected-but-eligibility-excluded
    host previews successfully (exit 0) showing its exclusion record and
    zero drafts — exclusions are a reportable outcome, not a CLI error.
  - `--planet P`: `pl_name` is globally unique by the snapshot contract
    (parser-enforced), so ambiguity is structurally impossible; P not
    found ⇒ exit 2; P found but its host not selected/rejected ⇒ exit 2
    with the host's rejection/target reason; host selected but
    eligibility-excluded ⇒ exit 0 with the exclusion record and zero
    drafts (symmetric with `--system`).

## 4. Output modes and schema

### 4.1 Modes

| Mode | Trigger | `drafts` array | Bounding |
|---|---|---|---|
| `summary` | no `--system`/`--planet` | `[]` | counts + bounded diagnostic lists (§4.2) |
| `system` | `--system H` | all drafts of H | one system (≤ its planet count) |
| `planet` | `--planet P` | the one draft | one planet |

Summary mode never dumps all systems (REQ-008-005); per-draft detail
requires explicit selection. The `mode` field in the payload states which
mode produced it.

### 4.2 Bounded diagnostic lists (summary mode)

`eligibility.exclusions`, `drafts_summary.mu_mismatches`, and
`drafts_summary.low_quality_tperi` are sorted by planet/hostname ascending
and **capped at 64 entries** with an explicit `*_truncated: true` marker —
bounded, never silently truncated. (On the pinned snapshot: 2 exclusions,
21 μ mismatches, 1 low-quality Tperi — all far below the cap; the cap
exists for future fixtures.)

### 4.3 JSON schema `k1007-orbit-preview/1` (normative key order)

```
{
  "schema_version": "k1007-orbit-preview/1",
  "mode": "summary" | "system" | "planet",
  "run": {
    "generator_key", "algorithm_version", "eligibility_policy_version",
    "seed": <uint64>, "config_identity": "<sha256 hex>",
    "epoch_anchor_bjd": <double>,
    "input_mode": "pinned_snapshot" | "fixture",
    "input_sha256": "<sha256 hex>", "input_bytes": <uint64>,
    "selection_target_systems": <int>
  },
  "selection": {
    "systems_selected": <int>, "rejections_total": <int>,
    "rejection_counts": [ {"reason", "count"} ]        // reason-ascending
  },
  "eligibility": {
    "hosts_evaluated": <int>, "hosts_eligible": <int>, "hosts_excluded": <int>,
    "exclusions": [ {"hostname", "reason_code", "reason_detail"} ],
    "exclusions_truncated": <bool>
  },
  "drafts_summary": {
    "drafts_total", "completed", "uncompleted", "blocked",
    "mu_from_relative_orbit", "mu_from_parent_mass",
    "flags_mu_crosscheck_mismatch", "flags_low_quality_tperi",
    "flags_normalization_guard",                    // must be 0 (R-STB-04)
    "phase_anchors": { "tperi_derived_m0", "generated_m0", "low_quality_tperi" },
    "mu_mismatches": [ { "planet", "system", "relative_difference",
                         "tolerance", "mu_selected_m3_s2", "mu_source" } ],
    "mu_mismatches_truncated": <bool>,
    "low_quality_tperi": [ {"planet", "system", "detail"} ],
    "low_quality_tperi_truncated": <bool>,
    "epoch_convention": "epoch_game_us = (t_BJD - <E0>) * 86400 * 1e6; all rows epoch_game_us = 0"
  },
  "drafts": [ <draft record> ]                      // [] in summary mode
}
```

Draft record (selection modes; `elements` empty and `mu_*`/`mu_crosscheck`
degraded for non-completed drafts — no fabricated provenance):

```
{
  "planet", "system", "state": "completed"|"uncompleted"|"blocked",
  "reason",                                        // "" when completed
  "elements": [ { "key", "value", "unit", "provenance",
                  "source_observation_key", "formula_id",
                  "reference_frame", "uncertainty", "uncertainty_kind",
                  "assumption_note" } x8 ]         // kElementKeys order;
                                                   // null for absent optionals
  "mu_source": "derived_from_relative_orbit" | "derived_from_parent_mass" | "",
  "mu_crosscheck": {
    "performed": <bool>, "not_performed_reason": <string|null>,
    "mu_relative_orbit_m3_s2": <double|null>,
    "mu_parent_mass_m3_s2": <double|null>,
    "relative_difference": <double|null>, "tolerance": <double|null>,
    "flagged": <bool>
  },
  "dominant_observation_key",
  "flags": [ <string> ],
  "derived_value_notes": [ <string> ],
  "run_context": <string>,
  "observed_inputs": [ { "property", "state": "observed"|"missing"|"malformed",
                         "value", "unit", "uncertainty", "note" } ]
  // st_mass + the six planet properties, fixed order; this is where
  // malformed/out-of-range inputs surface (never silently skipped)
}
```

Element units (explicit, REQ-008-006): `semi_major_axis_m` m,
`eccentricity` (dimensionless → `""`), the four angle elements deg,
`epoch_game_us` µs (integer value), `mu_m3_s2` m^3/s^2. Frame tags are the
core vocabulary verbatim: `n/a`, `sky`, `system_plane`,
`unspecified-completion`. Provenance classes: `observed`, `derived`,
`estimated`, `generated`.

### 4.4 μ cross-check reporting

For a completed draft with `mu_source = derived_from_relative_orbit` the
preview recomputes the mass-based μ as
`G·(M★_kg + M_pl_kg)` using the **same pure functions**
(`mu_from_parent_mass`) and the **same mass conversions** as the completion
core (`completion.cpp:203-218`, `completion.cpp:327-343`), under exactly
the core's condition (planet mass observed && host mass observed/finite/
> 0). Values are therefore bit-identical to the core's on the same
platform; a permanent test pins the recomputed `relative_difference`
against the value carried in the core's flag string for all 21 mismatched
planets (algorithm_version 0.1.0 coupling is documented here; a core
change bumps the version and fails that test). When the cross-check did
not run (no planet mass reported), `performed: false` with a reason — the
absence is reported, never hidden.

### 4.5 Text format

Human-readable rendering of the same data: header (schema version, mode,
input identity by hash — never by path), selection/eligibility/draft
counts, the bounded diagnostic lists, then (selection modes) per-draft
element table with provenance/frame/uncertainty, μ cross-check, flags, and
observed inputs. Same ordering rules as JSON. No timestamps, no paths.

## 5. Determinism and serialization

- **Canonical payload excludes**: wall-clock timestamps, filesystem paths
  (input identified by sha256+bytes; output path never appears), hostnames
  of the machine, locale, environment, and any nondeterministic metadata.
  Two runs with the same input bytes + seed on the same platform/toolchain
  are byte-identical (test: two runs, different working directories and
  output paths ⇒ identical bytes).
- **Stable numeric formatting**: doubles via `std::format` shortest
  round-trip (locale-independent); integers as plain decimal; optionals
  `null`. No printf locale dependency anywhere.
- **Canonical identity fields**: hostnames/planet names are used verbatim
  (the snapshot contract guarantees ASCII, unique `pl_name`); JSON string
  escaping covers `"`, `\`, and control characters < 0x20 (lowercase
  `\u00xx`); valid UTF-8 passes through unescaped (byte-deterministic).
- **Ordering**: pipeline canonical order throughout (hostname ascending,
  planet ascending); `rejection_counts` reason-ascending; diagnostic lists
  planet/hostname-ascending. No unordered-container iteration reaches any
  output.
- **Seed**: default 20261215 (the pinned canonical run). Any uint64 is
  accepted; changing the seed changes only generated elements
  (draws), never observed/derived values — the seed is a run parameter,
  reported in `run.seed`.

## 6. Exit statuses

| Code | Category | Meaning (diagnostic on stderr, names the option/path/expected value) |
|---|---|---|
| 0 | success | payload produced (stdout and/or `--output`) |
| 2 | usage | unknown option; missing value; conflicting options; bad seed/format; unknown/rejected identifier; `--force` without `--output` |
| 3 | input | file missing/unreadable; pin mismatch (expected vs actual shown); CSV/snapshot contract violation; selection failure (reserved host, insufficient hosts) |
| 4 | pipeline | adapter/eligibility/completion hard failure (fail-closed; unreachable for valid input — any occurrence is a defect, reported not swallowed) |
| 5 | output | target exists without `--force`; target is a directory; parent missing; target identical to input; open/write failure |

Diagnostics have the form `kepler1007-orbit-preview: <category>: <detail>`
and are actionable (what failed, what was expected, what to do). stdout
carries the payload only on success; all diagnostics go to stderr. No
error is ever silently skipped: every failure path exits nonzero with a
diagnostic (subprocess-tested, R021/R028).

## 7. Output file safety

- `--output PATH` is a **local file artifact only** — never a database
  write, never a cache. Without `--output`, nothing is written.
- Safety checks, all fail-closed exit 5 (before the pipeline runs):
  1. empty path ⇒ usage error (2);
  2. `PATH` identical to the input file ⇒ refuse (input is protected);
  3. existing directory ⇒ refuse;
  4. existing file without `--force` ⇒ refuse ("use --force to overwrite");
  5. missing parent directory ⇒ refuse (no implicit directory creation);
  6. open/write failure ⇒ refuse with the OS reason.
- `--force` overwrites an existing regular file only after the same
  checks; it never creates directories and never touches the input.
- Write ordering: payload fully rendered in memory first; the file is
  written only after every pipeline step succeeded. A failed run leaves no
  output file behind.

## 8. Limitations (documented, REQ-008-006/R025)

- **Floating-point bit identity is platform-dependent.** The determinism
  contract is bit-identical on the same platform/toolchain (IEEE-754
  doubles, `+ - * /` and `sqrt` correctly rounded, `cbrt`/`pow` per the
  physical formula; baseline x86-64, no FMA contraction) and semantically
  identical cross-platform (`orbital_math.hpp:5-12` policy). The pinned
  canonical hashes fix this platform's behavior; a different toolchain may
  differ in the last bits of derived doubles. This is a documented
  limitation, not a hidden one.
- The preview is **analytic screening**: element-range and
  self-consistency validation only. It does not prove long-term N-body
  stability (REQ-008-007), and mixed-frame rows (sky-frame observed i +
  unspecified-completion Ω/ω) must not be used as one consistent frame
  (`reference-frame-and-epoch.md` §1.3).
- Generated Ω/ω/M0 are deterministic completions in an undeclared frame,
  not physical measurements; the payload labels their provenance
  accordingly everywhere.
- Fixture mode trusts the caller's fixture (no pin); it is for tests and
  explicit offline inputs, not for re-deriving the pinned catalog.

## 9. Representative cases and permanent test plan (R026/R028)

All positive examples are **real rows of the pinned snapshot** (selected
by inspection, never invented); negative fixtures are explicitly synthetic
malformed rows (the pinned snapshot is clean — there are no non-ASCII
hostnames, duplicate `pl_name`s, or unit columns to reuse; units are fixed
per column by the K1007-004 mapping, so a "wrong units" CSV is
structurally impossible — the nearest expressible negative paths are
malformed/out-of-range values, exercised below).

Fixture rows (extracted programmatically from the real snapshot by the
test binary — 8 host classes):

| Case (REQ-008-007) | System / planet | Real-snapshot facts |
|---|---|---|
| representative near-90° sky inclination + μ mismatch | `Kepler-1007` / `Kepler-1007 b` | i=89.94° observed (frame sky, verbatim — never "near-polar"); e=0 **observed**; Tperi missing ⇒ M0 generated; μ rel-diff 0.2482 flagged |
| multi-star host (no companions generated) | `11 Com` (sy_snum=2), `55 Cnc B` (sy_snum=2, planets b+c), `HIP 41378` (6 planets) | exactly one draft set per host; no companion bodies anywhere in the pipeline |
| measured periapsis timing (M0 golden) | `11 Com b` | Tperi=2454519.4, P=323.21 ⇒ M0 = 6.170601157…° (reference-frame-and-epoch.md §6) |
| missing periapsis timing | `Kepler-1007 b`, `1RXS J160929.1-210524 b` | Tperi not reported ⇒ generated M0, labeled generated |
| observed circular orbit | `14 And b` (e=0.000000 observed), `55 Cnc B b/c` | e=0 is an **observation** (class observed, not the generated assumption) |
| missing eccentricity (generated e=0 + canonical ω=0) | `1RXS J160929.1-210524 b` | e not reported ⇒ generated assumption; ω canonical 0 |
| both host-mass exclusions | `2MASS J11011926-7732383` (planet b), `2MASS J16262785-2625152` (planet KOINTREAU-4 b) | st_mass not reported ⇒ `host_mass_unavailable`; zero drafts; exclusion reported |
| multi-planet system | `HIP 41378` (b–g), incl. observed i=95.0° (g) | 6 drafts; near-edge-on sky inclinations preserved verbatim |
| μ mismatch | `Kepler-1007 b`, `HIP 41378 d/e` | flagged, values preserved |
| no-mismatch control | `11 Com b`, `14 And b` | completed, zero flags |
| conflicting observations | `Kepler-1007 b` (a from one source, P from another) | μ cross-check flag is the record; nothing corrected |

Synthetic negative fixtures (clearly marked, build-tree only):

| Negative case | Construction | Expected |
|---|---|---|
| malformed ID (non-ASCII hostname) | valid header + Kepler-1007 row + one row with non-ASCII hostname | selection rejects class; `--system` ⇒ exit 2 with `non_ascii_designation` |
| duplicate planet IDs | header + Kepler-1007 row + two rows with same pl_name | parser contract violation ⇒ exit 3 |
| bad values / wrong-order-of-magnitude | pl_orbper = "abc" / pl_orbsmax out of bounds | property rejection ⇒ `malformed` observed-input state surfaced; no silent skip |
| malformed CSV / wrong header / truncated file | hand-written | exit 3 |
| bad pin | real snapshot bytes with one byte flipped, via `--snapshot` | exit 3, expected-vs-actual sha256 shown |

Permanent subprocess tests (`tests/test_orbit_preview.cpp`, CTest
`kepler_orbit_preview_acceptance`, registered through
`tests/orbit_preview_acceptance.cmake` with the same pin/decompression
pattern as K1007-007):

1. exit codes + stderr diagnostics for every negative row above (R021);
2. `--help` exit 0 with usage (R019);
3. summary mode on the real snapshot: counts (101/99/2, 213/213/0/0),
   21 μ mismatches with Kepler-1007 b rel-diff 0.2482…, 2 exclusions with
   both host names, 1 low_quality_tperi, normalization_guard = 0 (R020);
4. JSON schema keys + types + ordering as §4.3 (R022);
5. determinism: two runs, different CWD + different output paths ⇒
   byte-identical payload (R023);
6. overwrite: existing file refused (exit 5) without `--force`, replaced
   with it; directory/missing-parent/input-identical refusals (R024);
7. golden cases: Kepler-1007 b element set (i=89.94 sky observed verbatim,
   e=0 observed, M0 generated, epoch 0, μ flag), 11 Com b M0=6.170601157…,
   both exclusions, observed-circular vs generated-e provenance
   distinction, μ cross-check values pinned against the flag strings for
   all 21 planets (R026/R028, golden cases of reference-frame §6);
8. time round-trip: `bjd_to_epoch_game_us` / `epoch_game_us_to_bjd`
   inverse checks incl. exact integer cases (R017, header-only functions,
   exercised in-process);
9. shuffled-input order: fixture rows reversed ⇒ byte-identical JSON
   (pipeline canonicalizes before output);
10. all checks active in Debug **and** Release (no `assert`).

## 10. Build integration

- `src/CMakeLists.txt`: new target `kepler1007-orbit-preview` linking
  **only** the pure sources (csv_parser, normalize, selection,
  observations, eligibility, completion, canonical, orbit_rules) — no SDK
  component, no CURL, no DB. Additive; no existing target changed.
- `tests/CMakeLists.txt`: additive registration of
  `kepler_orbit_preview_acceptance` (pin script + binary), mirroring the
  K1007-007 pattern. Baseline tests untouched.
- No server/catalog/tool target, source, or behavior is modified
  (REQ-008-008/R029; verified by git diff review).