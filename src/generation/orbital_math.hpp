#pragma once

// K1007-007: pure orbital math (no I/O, no globals).
//
// Every formula is cited in K1007-006 generation-rules §5.4: Kepler III /
// two-body mu conventions (K1007-003 §6.4), mean anomaly linear in time
// (reference-frame §3.2), and the BJD <-> game-time mapping (reference-frame
// §3.1). Floating-point policy (architecture-proposal §3.3): + - * / and
// sqrt are correctly rounded; cbrt/pow are used only where the physical
// formula requires (Kepler III cube roots) — the determinism contract is
// bit-identical on the same platform/toolchain and semantically identical
// cross-platform (documented limitation, not hidden).

#include <cmath>
#include <cstdint>

namespace kepler::generation {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kSecondsPerDay = 86400.0;
inline constexpr double kMicrosecondsPerSecond = 1000000.0;

// frac(x) = x - floor(x) in [0, 1) (generation-rules §1).
inline double frac(double x) { return x - std::floor(x); }

// Angle normalization into [0, 360) (rule R-STB-04; orbit_rules
// canonicalize_angle_deg equivalent, kept local to avoid cross-module
// coupling of the pure core — the validator re-checks the result).
inline double normalize_angle_deg(double degrees) {
    double r = std::fmod(degrees, 360.0);
    if (r < 0.0) {
        r += 360.0;
    }
    // fmod can return exactly 360.0 for inputs just below a multiple due to
    // rounding; fold it (last-resort guard, activation is the caller's flag).
    if (r >= 360.0) {
        r = 0.0;
    }
    return r;
}

// R-CMP-MU1: mu = 4*pi^2 * a^3 / P^2 (exact two-body inversion of Kepler
// III; P in seconds, a in meters).
inline double mu_from_relative_orbit(double semi_major_axis_m,
                                     double period_seconds) {
    const double a3 =
        semi_major_axis_m * semi_major_axis_m * semi_major_axis_m;
    return (kTwoPi * kTwoPi) * a3 / (period_seconds * period_seconds);
}

// R-CMP-MU2 / K1007-003 §6.4 rule 1: mu = G * (M_parent + M_body).
inline double mu_from_parent_mass(double g_m3_kg1_s2, double parent_mass_kg,
                                  double body_mass_kg) {
    return g_m3_kg1_s2 * (parent_mass_kg + body_mass_kg);
}

// R-CMP-A2: a = (mu * P^2 / (4*pi^2))^(1/3) (Kepler III, two-body).
inline double semi_major_axis_from_period(double mu_m3_s2,
                                          double period_seconds) {
    const double a3 = mu_m3_s2 * period_seconds * period_seconds /
                      (kTwoPi * kTwoPi);
    return std::cbrt(a3);
}

// R-CMP-P1: P = 2*pi * sqrt(a^3 / mu).
inline double period_seconds_from_semi_major_axis(double mu_m3_s2,
                                                  double semi_major_axis_m) {
    return kTwoPi * std::sqrt(semi_major_axis_m * semi_major_axis_m *
                                  semi_major_axis_m /
                              mu_m3_s2);
}

// Reference-frame §3.1: epoch_game_us = (t_BJD - E0) * 86400 * 1e6 (linear,
// exact under the convention; game time zero <=> t_BJD = E0).
inline std::int64_t bjd_to_epoch_game_us(double t_bjd, double epoch_anchor_bjd) {
    return static_cast<std::int64_t>(std::llround(
        (t_bjd - epoch_anchor_bjd) * kSecondsPerDay * kMicrosecondsPerSecond));
}

// Inverse of bjd_to_epoch_game_us.
inline double epoch_game_us_to_bjd(std::int64_t epoch_game_us,
                                   double epoch_anchor_bjd) {
    return epoch_anchor_bjd +
           static_cast<double>(epoch_game_us) /
               (kSecondsPerDay * kMicrosecondsPerSecond);
}

// R-CMP-M0-1: M0 = 360 * frac((E0 - Tperi) / P_days), normalized to
// [0, 360). Exact for the two-body problem (mean anomaly is linear in
// time; Tperi is the M = 0 passage). Requires a finite P_days > 0 (the
// caller guarantees this; a non-positive P fails closed upstream).
inline double mean_anomaly_deg_from_tperi(double epoch_anchor_bjd,
                                          double tperi_bjd,
                                          double period_days) {
    return normalize_angle_deg(
        360.0 * frac((epoch_anchor_bjd - tperi_bjd) / period_days));
}

} // namespace kepler::generation