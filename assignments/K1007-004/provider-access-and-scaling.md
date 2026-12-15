# K1007-004 — Provider Access, Compliance and Scaling

Provider actually used: **NASA Exoplanet Archive** (operated by
Caltech/IPAC under contract with NASA, Exoplanet Exploration Program).
Access dates: 2026-12-14 (investigation) and the pinned acquisition date
recorded in the snapshot manifest (Phase C).

All statements below separate **published restrictions** (quoted/linked to
authoritative provider pages), **conservative project defaults** (our own
choices, stricter than anything published), and **unknowns** (not published
by the provider; absence of a published limit is NOT treated as unlimited
access).

## 1. Official services and documentation

| Item | Value |
|---|---|
| TAP sync endpoint (used) | `https://exoplanetarchive.ipac.caltech.edu/TAP/sync?query=<ADQL>&format=csv` |
| TAP documentation | https://exoplanetarchive.ipac.caltech.edu/docs/TAP/usingTAP.html (last updated 24 July 2026, accessed 2026-12-14) |
| API user guide | https://exoplanetarchive.ipac.caltech.edu/docs/program_interfaces.html (accessed 2026-12-14) |
| Pre-generated API queries | https://exoplanetarchive.ipac.caltech.edu/docs/API_queries.html (last updated 25 February 2026) |
| Bulk data download page | https://exoplanetarchive.ipac.caltech.edu/bulk_data_download (accessed 2026-12-14) |
| Acknowledgement requirements | https://exoplanetarchive.ipac.caltech.edu/docs/acknowledge.html (last updated 13 August 2025) |
| IRSA data terms of use | https://irsa.ipac.caltech.edu/data_use_terms.html (last updated 2026-11-23) |
| Authentication | None required (public service; no API key) |

The API user guide states the archive is "gradually transitioning its data
tables to the IVOA-compliant Table Access Protocol (TAP) service" and that
`ps` / `pscomppars` retrieval should use TAP ("This table has been retired.
Please use the archive's TAP service ... to programmatically retrieve these
data"). TAP is therefore the approved official interface for this assignment.

## 2. Published restrictions and guidance (provider-authored)

Short necessary passages only; full text at the linked authoritative pages.

1. **Query construction** (usingTAP.html, "Best Practices", accessed
   2026-12-14):
   - "Always specify a table, i.e., select+*+from+ps or
     select+*+from+pscomppars"
   - "Encode special characters in web queries, including plus signs (+) as
     %2B, %27 for a single quotation mark ('), %20 for a space, and %25 for
     letters ..."
   - "Queries must be on a single line."
   - "Be aware of case-sensitivity: ADQL and Oracle table and column names
     are not case-sensitive. However, values like CONFIRMED or CANDIDATE
     are case-sensitive, as well as object names ..."
   - "Use a TAP client when returning large data sets. If you're downloading
     the entire PS or PSCompPars tables in VOTable format, your web browser
     may struggle to display all of the results."
2. **Sync vs async** (usingTAP.html): "The archive's TAP service supports
   both synchronous and asynchronous queries, but most of the tables
   currently supported are small enough so synchronous queries should be
   adequate." Large/heavy queries are directed to the `/async` endpoint
   (job polling) by the community-facing documentation set; a server-side
   timeout exists on `/sync` (secondary sources consistently report this;
   the provider page does not publish a numeric timeout — see Unknowns).
3. **Bulk guidance** (bulk_data_download page): the published parallelism
   guidance ("do not run more than 4 wget scripts in parallel") applies to
   the pre-generated wget scripts for spectroscopic/time-series datasets,
   not to TAP table queries. It establishes provider intent that bulk
   acquisition should be modest and parallelism-limited.
4. **Result size**: the archive's API/TAP surface supports a `MAXREC`
   row-cap parameter; capped responses must not be treated as complete
   (community-documented behavior; provider pages do not publish a default
   MAXREC — see Unknowns). Our queries never rely on truncation: we request
   an explicit column set and validate row counts against pre-count queries.
5. **Citation/DOI**: usingTAP.html: "If you use any of the following data
   sets for your research, please cite the archive's DOI for the data."
   The archive service DOI is `10.26133/NEA45` (acknowledge.html).

## 3. Unknowns (NOT published by the provider)

- No numeric QPS/quota, concurrency ceiling, response-size limit, or
  retention/caching policy for TAP sync queries is published on the pages
  reviewed. These are treated as **unknown**, and the conservative defaults
  in §4 apply. We do not claim any numerical NASA quota.
- Whether specific aggregate values carry third-party (publisher) copyright
  constraints is not addressed on the archive pages; see §6 licensing
  analysis.
- Server-side sync timeout duration is unknown; our client timeout (30 s)
  and async-fallback design are our own conservative choices.

## 4. Conservative project defaults (stricter than published guidance)

Configurable per provider; defaults hard-capped for this assignment. No
automatic escalation beyond the 101 selected systems and their confirmed
planets.

| Parameter | Default | Notes |
|---|---|---|
| In-flight requests per provider | 1 | Serial only; no parallel requests |
| Minimum spacing between requests | 2 s | Well beyond any documented need |
| Request timeout | 30 s | Connect + total |
| Max response bytes | 32 MiB | Hard failure beyond cap |
| Max retries per request | 5 | Bounded exponential backoff |
| Backoff | base 2 s, factor 2, cap 60 s, full jitter | `Retry-After` (delta-seconds or HTTP-date) overrides backoff when larger |
| Retryable conditions | HTTP 429, 503, 502, 504, network/timeout errors | 4xx (except 429) fail closed, no retry |
| Throttling policy | After 2 consecutive 429/503 responses: stop and defer the run (no endpoint/identity/IP rotation, ever) | §5 of assignment |
| Max records per run | 20,000 rows | Assignment actual need: 6,477 (2026-12-14 snapshot); cap bounds any future runaway |
| Pagination | None needed: single bounded query; completeness validated by pre-count + exact row-count match | Incomplete/partial responses fail closed |
| User agent | `Kepler1007-K1007-004/1.0 (development; contact via project owner)` | Honest identification; no impersonation |

## 5. Request plan for this assignment (101 systems)

- **One** TAP sync query retrieves the entire `pscomppars` table with an
  explicitly selected column list (assignment §4: avoid per-object requests;
  the table is 6,477 rows — small enough for sync per provider guidance):
  - columns: identity (`hostname`, `pl_name`), discovery
    (`disc_year`, `discoverymethod`, `disc_facility`), system counts
    (`sy_snum`, `sy_pnum`), planet parameters
    (`pl_orbper`, `pl_orbsmax`, `pl_orbeccen`, `pl_rade`, `pl_bmasse`,
    `pl_orbtper`, `pl_controv_flag`), star parameters (`st_teff`, `st_mass`,
    `st_rad`, `st_spectype`), system position/distance (`ra`, `dec`,
    `sy_dist`, `sy_plx`), and the matching `*err1`/`*err2` uncertainty
    columns for each numeric parameter.
  - `order by pl_name asc` (stable, deterministic).
  - ADQL single-line; percent-encoded per provider best practices; spaces
    as `%20`; single quotes as `%27`.
- **One** pre-count query (`select count(*) from pscomppars`) executed
  immediately before the data query to detect snapshot drift between calls;
  mismatch fails closed (inconsistent snapshot).
- Total live requests for the whole assignment: **2** (plus at most the
  bounded retries on transient failures). Kepler-1007 identity was
  confirmed with 3 small exploratory queries during investigation (recorded
  in evidence/provider-queries.md). No stress-testing of provider limits.
- Caching: raw response bytes + metadata (URL, query, retrieval timestamp,
  SHA-256 checksum, row count) stored under a Git-ignored cache directory
  (`build/catalog-cache/`); a completed cache entry is reused without any
  new request (cache-hit mode); partial/interrupted downloads are written
  to a `.part` file and only renamed after checksum validation (safe
  resume: a re-run either reuses a complete valid cache entry or re-downloads
  once — no silent partial reuse). No secrets are stored in cache or logs.
- The durable, committable artifact is the **manifest** (101 system
  identities + expected planet membership + snapshot metadata), not the raw
  dump; the raw snapshot can be rebuilt from the recorded exact URL.

## 6. Attribution, licensing and redistribution (future game implications)

- **Archive-level terms**: the Exoplanet Archive is served through
  IPAC/IRSA. IRSA terms of use (last updated 2026-11-23) state: "Most data
  served by IRSA are public, with no usage restrictions, and fall under a
  CC0 license as per NASA policy" and "These data can be used freely,
  without requesting permission, for either commercial or non-commercial
  purposes", with appropriate acknowledgement expected. The IRSA terms also
  note that "a few of our data sets are copyrighted under a different
  license ... and cannot be used for commercial purposes without
  permission" (e.g., Euclid, CC BY-NC 3.0 IGO) — **not all public
  scientific data share one license**; we assume no license beyond what the
  provider states for the specific data used.
- **Data used here**: confirmed exoplanet parameter values from
  `pscomppars`. These are factual catalogue values compiled by the archive
  from peer-reviewed literature; the archive itself asks users to cite its
  DOI (`10.26133/NEA45`) and the archive paper (Christiansen et al. 2025,
  PASP/PSJ 10.3847/PSJ/ade3c2), and to "acknowledge that reference
  directly" when using data from a specific literature reference (our
  snapshot preserves per-value `*_reflink` provenance columns to support
  this).
- **Requested acknowledgements** for specific survey datasets served by the
  archive (WASP, KELT, MOA, UKIRT, etc.) apply when using those datasets'
  own products; our import uses only archive-compiled parameter values, but
  the conservative project position for a future publicly distributed or
  commercial game is:
  1. include the archive's standard acknowledgment text in credits;
  2. cite the archive DOI and Christiansen et al. (2025);
  3. preserve per-planet reference provenance (stored in
     `catalog_observations` reflink columns) so individual literature
     references can be acknowledged;
  4. make no claim of endorsement by NASA/Caltech/IPAC (consistent with the
     general IPAC policy principle that endorsement "must not be claimed or
     implied");
  5. before any commercial distribution, re-verify the license position for
     the exact snapshot used and contact the archive Helpdesk if any
     ambiguity remains (the assignment's stop-condition applies then).
- **No secrets** are embedded in any cached response, manifest, or log.

## 7. Expansion scenarios (10,000 / 100,000 / 1,000,000+ systems)

Measured (2026-12-14 investigation and Phase C acquisition): see
`evidence/acquisition-run.md` for the exact request URL, bytes transferred,
wall time, and row counts of the pinned snapshot. Summary of what is
measured vs assumed:

| Scale | Systems→planet rows (est.) | Requests | Bytes (est.) | Time (est.) | Storage (est.) | Basis |
|---|---|---|---|---|---|---|
| This assignment | 101 → ~150 | 2 | measured (see evidence) | measured | snapshot ≈ a few MB | measured |
| 10,000 systems | ~15,000 planet rows | 2–4 | ≈ snapshot size × ~2.5 | < 1 min | ≈ 10 MB | extrapolated from measured per-row byte cost |
| 100,000 systems | ~150,000 rows | 4–8 (partitioned by hostname range) | ≈ snapshot × ~25 | minutes | ≈ 100 MB | extrapolated; sync endpoint may time out — use `/async` or partitioning |
| 1,000,000+ systems | ≥ 1.5M rows (whole archive scale and beyond) | many (partitioned) or whole-table bulk export | hundreds of MB–GB | tens of minutes+ | ≈ 1 GB+ | **assumption-bound**: at whole-archive scale the provider's own bulk/wget interfaces or direct archive staff coordination would be required; per the published guidance, large datasets should use TAP clients/async, and sustained high-volume acquisition would need provider coordination/permission — a Helpdesk ticket, not silent scaling |

Key scaling facts:
- The current whole-table snapshot (6,477 rows) is retrieved in a **single
  sync request**; acquisition cost at this scale is dominated by one
  request, so the 101-system subset does NOT reduce transferred bytes (the
  archive has no per-host filter that is cheaper than filtering locally —
  a `where hostname in (...)` list of 101 names would actually lengthen the
  URL and add escaping risk; we instead take the documented whole-table
  query and filter deterministically offline).
- Beyond ~100k rows, `/sync` timeout risk rises; the design already
  partitions conceptually by hostname prefix and would switch to `/async`
  job polling (documented provider endpoint) without changing the pipeline.
- Storage: raw snapshot is O(rows); the committable manifest stays O(101).

## 8. Compliance gate conclusion

No published provider restriction conflicts with the request pattern above
(2 bounded, serial, cached, checksummed requests against a public
key-free service with an explicitly documented bulk-query pattern). The
assignment's stop-condition (§4: "provider policies are unclear in a way
that materially affects the proposed request pattern") is **not triggered**.
Unknowns are handled by conservative defaults (§4), not by assuming
unlimited access.