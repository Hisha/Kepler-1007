#pragma once

// K1007-012 Phase 3: pure two-body Keplerian propagation (REQ-012-006).
//
// The production Keplerian propagator for ACTIVE orbits (the `orbits`
// table populated by the gated K1007-012 activation engine). It is the
// production form of the reference math validated live in
// tests/test_schema_live.cpp under the K1007-008 frame contract
// (reference-frame-and-epoch.md §3): right-handed 3-1-3 construction
// (Murray & Dermott 1999 form), positive counterclockwise angles,
// n = +2 pi / P, linear-in-time mean anomaly, Newton-Raphson Kepler
// solver. No N-body integration, no circular-orbit shortcut, no
// small-angle approximation (REQ-012-006).
//
// Time axis: game time is the linear BJD day-offset axis in MICROSECONDS
// (orbital_math.hpp: epoch_game_us = (t_BJD - E0) * 86400 * 1e6). The
// epoch-to-evaluation delta is converted from that stored axis to seconds
// before the mean-motion multiplication; every operation after the
// conversion replicates the reference star_position operation order for
// bit-identical results (see tests/test_server_orbits.cpp GOLD section).
//
// Pure header/source: no SDK, no database, no environment dependencies.

#include <cstdint>
#include <span>
#include <string>

namespace kepler::sim {

// Right-handed Cartesian vector (meters when holding a position).
struct Vec3d final {
    double x{0.0};
    double y{0.0};
    double z{0.0};
};

// One active orbit row (`orbits`, V003) in schema storage units: angles in
// degrees, distances in meters, mu in m^3/s^2, epoch in game-time
// microseconds. The loader validates schema CHECK ranges before attaching
// these; propagate_position re-validates numerical soundness fail-closed.
struct KeplerElements final {
    double semi_major_axis_m{0.0};
    double eccentricity{0.0};
    double inclination_deg{0.0};
    double lon_asc_node_deg{0.0};
    double arg_periapsis_deg{0.0};
    double mean_anomaly_at_epoch_deg{0.0};
    std::int64_t epoch_game_us{0};
    double mu_m3_s2{0.0};
};

// Newton-Raphson solver of Kepler's equation M = E - e sin E.
// Seed E0 = M; cap 50 iterations; accept when |delta E| < 1e-14.
// Exact operational replica of the reference solver in
// tests/test_schema_live.cpp (K1007-008 §3); non-convergence is an error,
// never a partial answer.
bool solve_kepler(double mean_anomaly_rad, double eccentricity,
                  double& eccentric_anomaly_rad, std::string& error_out);

// Perifocal -> inertial rotation: right-handed 3-1-3 sequence
// R_z(node) * R_x(inclination) * R_z(arg_periapsis), angles in degrees
// (project frame contract, reference-frame-and-epoch.md §7). Exact
// operational replica of the reference rotation in
// tests/test_schema_live.cpp.
Vec3d rotate_to_inertial(const Vec3d& perifocal, double inclination_deg,
                         double arg_periapsis_deg, double node_deg);

// Propagates the position of an orbiting body RELATIVE TO ITS ORBITAL
// FOCUS (the parent body) at the given game time (microseconds on the
// epoch_game_us axis; the parent's own offset is the caller's composition
// concern). Operation order (reference star_position replica):
//   period = 2 pi sqrt(a^3 / mu)                     [seconds]
//   n      = 2 pi / period                           [rad/s]
//   dt     = (game_time_us - epoch_game_us) / 1e6    [seconds]
//   M      = normalize_2pi(M0_rad + n dt)
//   E      = solve_kepler(M, e)
//   r_pf   = (a (cos E - e), a sqrt(1 - e^2) sin E, 0)
//   r      = rotate_to_inertial(r_pf, i, omega, node)
//
// Fail-closed validation: every input finite; a > 0; 0 <= e < 1; mu > 0;
// period finite and positive; the epoch-delta subtraction free of integer
// overflow. Angle ranges are the loader's schema-fidelity concern; this
// function accepts any finite angle (the wrap is total). On failure,
// error_out is actionable and position_out is untouched.
bool propagate_position(const KeplerElements& elements,
                        std::int64_t game_time_us, Vec3d& position_out,
                        std::string& error_out);

// K1007-013 Phase 3 (REQ-013-006): hierarchical composition of a body's
// position in the system reference frame. `chain_bottom_up` lists the body's
// orbit chain starting at the body itself: its own elements first, then its
// parent's, and so on, ending with the topmost orbiting body — the last
// entry's orbital focus has no orbit row (e.g. the system's star), so the
// chain-terminating body IS the frame origin and no extra offset applies.
// (Catalog system positions are unknown for every seeded system — all 101
// rows carry position_quality 'unknown' — so system-relative composition is
// the faithful frame; see progress register D09.)
//
// Every link propagates with the production two-body operation order at its
// OWN epoch (links may carry different epoch_game_us values); the relative
// positions are accumulated in the order listed (bottom-up accumulation —
// fixed by this contract for bit-reproducibility across rebuilds).
//
// Fail-closed: empty chain is an error; any link propagation failure fails
// the whole composition (position_out untouched); a non-finite sum is an
// error. The function never walks parents itself (the caller builds the
// chain), so it cannot loop; the loader/tool walker owns cycle detection.
bool hierarchical_position(std::span<const KeplerElements> chain_bottom_up,
                           std::int64_t game_time_us, Vec3d& position_out,
                           std::string& error_out);

} // namespace kepler::sim