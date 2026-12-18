# K1007-008 preview samples

Deterministic payload samples produced by the read-only
`kepler1007-orbit-preview` CLI (Release build, `schema
k1007-orbit-preview/1`) over the pinned K1007-004 snapshot. These are the
reference-frame/epoch examples referenced by
`assignments/K1007-008/reference-frame-and-epoch.md` §6 and the
representative-case table of `assignments/K1007-008/preview-contract.md`
§9. They are evidence only — nothing here is loaded by any test or
production code.

## Provenance

- Input (read-only, pinned): `assignments/K1007-004/artifacts/pscomppars-k1007-004.csv.gz`
  (sha256 `6a049dd74ae6960d09fa600e136e36c4535367da4ec396662d77d4ede3ea49e3`,
  1085150 B), decompressed to the canonical CSV (sha256
  `0ce2537e6c7e9dc5e1992f157d62c2e958a45e7bf7fb4383769d59f7f956a42c`,
  15296268 B, 6477 data rows).
- Binary: `build/release/src/kepler1007-orbit-preview` (CMake Release,
  GCC 15.2.0), generated 2026-12-15.
- Every payload is reproducible byte-for-byte on any platform that formats
  IEEE-754 doubles with shortest-round-trip (the documented limitation in
  `preview-contract.md` §8.1). The payloads contain no wall-clock values
  and no filesystem paths (contract §5), so the files are stable.

## Commands (each sample is exactly one invocation)

| File | Command (after `kepler1007-orbit-preview`) |
|---|---|
| `summary-text.txt` | `--snapshot <csv>` |
| `summary-json.json` | `--snapshot <csv> --format json` |
| `kepler-1007-system.json` | `--snapshot <csv> --system "Kepler-1007" --format json` |
| `kepler-1007-system-text.txt` | `--snapshot <csv> --system "Kepler-1007"` |
| `kepler-1007-b-planet.json` | `--snapshot <csv> --planet "Kepler-1007 b" --format json` |
| `11-com-b-planet.json` | `--snapshot <csv> --planet "11 Com b" --format json` |
| `hip-41378-system.json` | `--snapshot <csv> --system "HIP 41378" --format json` |
| `excluded-host-2mass-j11011926-7732383.json` | `--snapshot <csv> --system "2MASS J11011926-7732383" --format json` |
| `excluded-planet-kointreau-4-b.json` | `--snapshot <csv> --planet "KOINTREAU-4 b" --format json` |
| `bd-plus-15-2375-b-planet.json` | `--snapshot <csv> --planet "BD+15 2375 b" --format json` |
| `14-and-b-planet.json` | `--snapshot <csv> --planet "14 And b" --format json` |
| `1rxs-j160929-1-210524-b-planet.json` | `--snapshot <csv> --planet "1RXS J160929.1-210524 b" --format json` |

## What each sample demonstrates

- `summary-*`: bounded batch summary — 101 selected systems, 218 rejections
  (all `inconsistent_host_parameters`), 99 eligible, 2 exclusions
  (`host_mass_unavailable`), 213 completed drafts, 21 μ cross-check
  mismatch flags, 1 `low_quality_tperi`, 0 normalization guards; epoch
  convention string.
- `kepler-1007-b-planet.json` / `kepler-1007-system*.json`: the audit
  subject. Inclination 89.94° preserved verbatim as a SKY-plane observed
  value (never reinterpreted); e=0 observed; M0=62.63677708070525°
  generated from Tperi with the documented 3-1-3 convention;
  `epoch_game_us=0`; μ from the relative orbit with the preserved
  `mu_crosscheck_mismatch` flag (relative difference
  0.2482352921056694 > 0.1). `kepler-1007-system.json` differs from
  `kepler-1007-b-planet.json` only in `mode`/selection scope because
  Kepler-1007 has exactly one planet.
- `11-com-b-planet.json`: measured periapsis timing case — Tperi=2454519.4,
  P=323.21 d ⇒ M0=6.170601157245557° (golden value,
  `reference-frame-and-epoch.md` §6); zero flags.
- `hip-41378-system.json`: multi-planet host (6 drafts) with μ
  cross-check mismatches on d and e; inclination 95° observed on g.
- `excluded-host-*` / `excluded-planet-*`: eligibility-excluded hosts are
  selected but produce an exclusion record and zero drafts — the observable
  no-placeholder path (no 1 M_sun default, no invented values).
- `bd-plus-15-2375-b-planet.json`: `low_quality_tperi` flag (uncertainty
  700 > 0.5·P), value preserved.
- `14-and-b-planet.json`: circular-orbit convention — e=0 observed.
- `1rxs-j160929-1-210524-b-planet.json`: missing periapsis timing — e=0
  generated and ω=0 generated (no Tperi in the snapshot).
