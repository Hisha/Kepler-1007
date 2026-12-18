// K1007-012 Phase 3: pure two-body Keplerian propagation implementation.
// See kepler_propagation.hpp for the contract and the reference-math
// lineage (test_schema_live.cpp star_position, K1007-008 §3).

#include "sim/kepler_propagation.hpp"

#include <cmath>
#include <limits>

namespace kepler::sim {
namespace {

// Same pi literal as the reference implementation (bit-identical constants).
constexpr double kPi = 3.14159265358979323846;
constexpr double kMicrosecondsPerSecond = 1.0e6;

bool all_inputs_finite(const KeplerElements& elements) noexcept {
    return std::isfinite(elements.semi_major_axis_m) &&
           std::isfinite(elements.eccentricity) &&
           std::isfinite(elements.inclination_deg) &&
           std::isfinite(elements.lon_asc_node_deg) &&
           std::isfinite(elements.arg_periapsis_deg) &&
           std::isfinite(elements.mean_anomaly_at_epoch_deg) &&
           std::isfinite(elements.mu_m3_s2);
}

} // namespace

bool solve_kepler(double mean_anomaly_rad, double eccentricity,
                  double& eccentric_anomaly_rad, std::string& error_out) {
    double E = mean_anomaly_rad; // seed E0 = M (reference solver)
    for (int iteration = 0; iteration < 50; ++iteration) {
        const double f = E - eccentricity * std::sin(E) - mean_anomaly_rad;
        const double fp = 1.0 - eccentricity * std::cos(E);
        const double delta = f / fp;
        E -= delta;
        if (std::fabs(delta) < 1e-14) {
            eccentric_anomaly_rad = E;
            return true;
        }
    }
    error_out =
        "Kepler solver did not converge within 50 iterations (cap)";
    return false;
}

Vec3d rotate_to_inertial(const Vec3d& perifocal, double inclination_deg,
                         double arg_periapsis_deg, double node_deg) {
    const double i = inclination_deg * kPi / 180.0;
    const double w = arg_periapsis_deg * kPi / 180.0;
    const double n = node_deg * kPi / 180.0;
    const double cw = std::cos(w), sw = std::sin(w);
    const double cn = std::cos(n), sn = std::sin(n);
    const double ci = std::cos(i), si = std::sin(i);
    Vec3d out;
    out.x = perifocal.x * (cn * cw - sn * sw * ci) -
            perifocal.y * (cn * sw + sn * cw * ci);
    out.y = perifocal.x * (sn * cw + cn * sw * ci) -
            perifocal.y * (sn * sw - cn * cw * ci);
    out.z = perifocal.x * (sw * si) + perifocal.y * (cw * si);
    return out;
}

bool propagate_position(const KeplerElements& elements,
                        std::int64_t game_time_us, Vec3d& position_out,
                        std::string& error_out) {
    // Fail-closed numerical validation (schema CHECK ranges are the
    // loader's concern; finiteness and soundness are this layer's).
    if (!all_inputs_finite(elements)) {
        error_out = "orbit elements contain a non-finite value";
        return false;
    }
    if (!(elements.semi_major_axis_m > 0.0)) {
        error_out = "semi-major axis must be positive";
        return false;
    }
    if (!(elements.eccentricity >= 0.0 && elements.eccentricity < 1.0)) {
        error_out = "eccentricity must be in [0, 1)";
        return false;
    }
    if (!(elements.mu_m3_s2 > 0.0)) {
        error_out = "mu must be positive";
        return false;
    }

    // Integer-overflow guard for the epoch delta (fail closed).
    const bool delta_overflows =
        (elements.epoch_game_us > 0 &&
         game_time_us < std::numeric_limits<std::int64_t>::min() +
                            elements.epoch_game_us) ||
        (elements.epoch_game_us < 0 &&
         game_time_us > std::numeric_limits<std::int64_t>::max() +
                            elements.epoch_game_us);
    if (delta_overflows) {
        error_out = "game time is out of range for the orbit epoch";
        return false;
    }

    const double period = 2.0 * kPi * std::sqrt(elements.semi_major_axis_m *
                                                    elements.semi_major_axis_m *
                                                    elements.semi_major_axis_m /
                                                elements.mu_m3_s2);
    if (!std::isfinite(period) || !(period > 0.0)) {
        error_out = "orbital period is not finite and positive";
        return false;
    }
    const double mean_motion = 2.0 * kPi / period;
    const double delta_seconds =
        static_cast<double>(game_time_us - elements.epoch_game_us) /
        kMicrosecondsPerSecond;

    double mean_anomaly =
        elements.mean_anomaly_at_epoch_deg * kPi / 180.0 +
        mean_motion * delta_seconds;
    // Wrap into [0, 2π) for solver conditioning (reference operation).
    mean_anomaly = std::fmod(mean_anomaly, 2.0 * kPi);
    if (mean_anomaly < 0) {
        mean_anomaly += 2.0 * kPi;
    }

    double E = 0.0;
    if (!solve_kepler(mean_anomaly, elements.eccentricity, E, error_out)) {
        return false;
    }

    const Vec3d perifocal{elements.semi_major_axis_m * (std::cos(E) - elements.eccentricity),
                          elements.semi_major_axis_m *
                                  std::sqrt(1.0 - elements.eccentricity *
                                                      elements.eccentricity) *
                              std::sin(E),
                          0.0};
    const Vec3d result = rotate_to_inertial(perifocal, elements.inclination_deg,
                                            elements.arg_periapsis_deg,
                                            elements.lon_asc_node_deg);
    if (!std::isfinite(result.x) || !std::isfinite(result.y) ||
        !std::isfinite(result.z)) {
        error_out = "propagated position is not finite";
        return false;
    }
    position_out = result;
    return true;
}

bool hierarchical_position(std::span<const KeplerElements> chain_bottom_up,
                           std::int64_t game_time_us, Vec3d& position_out,
                           std::string& error_out) {
    if (chain_bottom_up.empty()) {
        error_out = "empty orbit chain";
        return false;
    }

    // Bottom-up accumulation in contract order: link[0] is the body's own
    // offset from its focus, link[i] (i >= 1) is focus[i-1]'s offset from
    // its own focus, so a plain running sum yields the position of the body
    // relative to the chain-terminating body (the system frame origin).
    Vec3d position{0.0, 0.0, 0.0};
    for (std::size_t i = 0; i < chain_bottom_up.size(); ++i) {
        Vec3d link{0.0, 0.0, 0.0};
        if (!propagate_position(chain_bottom_up[i], game_time_us, link,
                                error_out)) {
            return false;
        }
        position.x += link.x;
        position.y += link.y;
        position.z += link.z;
    }

    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        !std::isfinite(position.z)) {
        error_out = "hierarchical composition produced a non-finite position";
        return false;
    }
    position_out = position;
    return true;
}

} // namespace kepler::sim