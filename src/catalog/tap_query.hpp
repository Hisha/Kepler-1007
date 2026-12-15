#pragma once

// K1007-004 Phase B: NASA Exoplanet Archive TAP query construction and URL
// encoding (catalog-mapping-and-selection.md §3, decision D-TABLE).
//
// The pinned snapshot is a single TAP sync query against `pscomppars`
// (Planetary Systems Composite Parameters: exactly one row per confirmed
// planet, archive composite values with *_err1/*_err2 bounds and *_reflink
// provenance). The column list below is the COMPLETE explicit field set —
// no SELECT * — with a stable total order (order by pl_name asc) so that
// the same snapshot bytes always parse and select identically.
//
// Pure string construction only: no network, no I/O. The encoded request
// URL is built here so tests can pin the exact wire format.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace kepler::catalog {

// Official TAP sync endpoint of the NASA Exoplanet Archive (recorded in
// provider-access-and-scaling.md §1; access date 2026-12-14).
inline constexpr std::string_view kTapSyncEndpoint =
    "https://exoplanetarchive.ipac.caltech.edu/TAP/sync";

// Catalog source identity written to catalog_sources (mapping §5.1).
inline constexpr std::string_view kSourceKey = "nasa-nexsci-pscomppars";
inline constexpr std::string_view kSourceDisplayName =
    "NASA Exoplanet Archive: Planetary Systems Composite Parameters";
inline constexpr std::string_view kSourceDescription =
    "IVOA TAP sync; DOI 10.26133/NEA45; K1007-004";

// Explicit snapshot column list (mapping §3). Order matters: the CSV header
// must match this list exactly (fail closed otherwise). Verified against
// TAP_SCHEMA 2026-12-14; `dec_reflink` does not exist in the source table
// and is therefore absent here.
inline constexpr std::vector<std::string_view> kSnapshotColumns() {
    return {
        "hostname", "pl_name", "disc_year", "discoverymethod",
        "disc_facility", "sy_snum", "sy_pnum", "ra", "dec", "sy_dist",
        "sy_disterr1", "sy_disterr2", "sy_plx", "sy_plxerr1", "sy_plxerr2",
        "st_teff", "st_tefferr1", "st_tefferr2", "st_mass", "st_masserr1",
        "st_masserr2", "st_rad", "st_raderr1", "st_raderr2", "st_spectype",
        "st_lum", "st_lumerr1", "st_lumerr2", "st_met", "st_meterr1",
        "st_meterr2", "pl_orbper", "pl_orbpererr1", "pl_orbpererr2", "pl_orbsmax",
        "pl_orbsmaxerr1", "pl_orbsmaxerr2", "pl_orbeccen",
        "pl_orbeccenerr1", "pl_orbeccenerr2", "pl_orbtper", "pl_orbtpererr1",
        "pl_orbtpererr2", "pl_orbincl", "pl_orbinclerr1", "pl_orbinclerr2",
        "pl_rade", "pl_radeerr1", "pl_radeerr2", "pl_bmasse",
        "pl_bmasseerr1", "pl_bmasseerr2", "pl_eqt", "pl_eqterr1",
        "pl_eqterr2", "pl_controv_flag", "ra_reflink", "sy_dist_reflink",
        "sy_plx_reflink", "st_teff_reflink", "st_mass_reflink",
        "st_rad_reflink", "st_spectype_reflink", "st_lum_reflink",
        "st_met_reflink", "pl_orbper_reflink", "pl_orbsmax_reflink",
        "pl_orbeccen_reflink", "pl_orbtper_reflink", "pl_orbincl_reflink",
        "pl_rade_reflink", "pl_bmasse_reflink", "pl_eqt_reflink",
    };
}

// Drift-detection pre-count query (mapping §3): one row, one column.
std::string build_precount_query();

// The pinned snapshot query: explicit columns, stable total order
// (order by pl_name asc). Single line, ASCII only.
std::string build_snapshot_query();

// Percent-encodes a query string for use as a URL parameter value
// (RFC 3986 unreserved set A-Za-z0-9-_.~ passes through; everything else
// becomes %XX over the UTF-8 bytes). The TAP queries are pure ASCII by
// construction; encoding is defense in depth and is pinned by tests.
std::string url_encode(std::string_view text);

// Builds the full TAP sync request URL for a query in CSV format:
//   <endpoint>?query=<encoded>&format=csv
// (parameter names verified against the working access pattern recorded in
// provider-access-and-scaling.md §1).
std::string build_tap_url(std::string_view endpoint,
                          std::string_view query);

} // namespace kepler::catalog
