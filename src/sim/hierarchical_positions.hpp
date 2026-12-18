#pragma once

// K1007-013 Phase 3 (REQ-013-006): hierarchical position composition over
// the loaded universe — the moon -> planet -> star transform.
//
// The dedicated server's universe loader attaches every active orbit row to
// its orbiting body (K1007-012 read path; moon rows are ordinary orbit rows).
// This module turns that hierarchy into positions: it walks a body's parent
// chain through the attached orbits, propagates every link with the
// production two-body Keplerian propagator (sim/kepler_propagation.hpp —
// full Kepler, no N-body substitution, no circular-orbit shortcut), and
// composes the relative offsets bottom-up.
//
// Frame: the system reference frame with the chain's ANCHOR at the origin.
// The anchor is the topmost body whose orbital focus has no orbit row — in
// this catalog always the system's star (all 211 activated planet orbits are
// star-parented, and every system's galactic position is unknown: all 101
// systems carry position_quality 'unknown', so no absolute galactic frame is
// representable; see progress register D09). Units and time axis are the
// schema storage units: meters, degrees, game-time microseconds on the
// epoch_game_us axis (identical for every link; links with different epochs
// are handled correctly — each link propagates from its OWN epoch).
//
// Deferred parents: a moon whose parent planet has no orbit row (the two
// deferred circumbinary families and any future partial activation) loads
// successfully — startup tolerance is the loader's contract — but its
// absolute system position is NOT representable: the anchor (the deferred
// planet) has no position of its own. absolute_body_position fails closed
// with an actionable diagnostic in that case; build_orbit_chain still
// reports the (single-link) chain and the anchor, so callers can obtain the
// moon's position RELATIVE TO ITS PARENT if ever needed.
//
// Pure module: no SDK, no database, no environment dependencies.

#include <cstdint>
#include <string>
#include <vector>

#include "sim/kepler_propagation.hpp"
#include "sim/universe.hpp"

namespace kepler::sim {

// Defensive depth cap for parent-chain walks. Real hierarchies are shallow
// (moon -> planet -> star); the cap bounds pathological data without
// rejecting anything the schema can legitimately produce.
inline constexpr std::size_t kMaxOrbitChainDepth = 1024;

// Builds the bottom-up orbit chain of `body_id`: the body's own elements
// first, then each parent's in turn, ending with the topmost orbiting body
// (chain_out[chain_out.size() - 1]). The anchor is reported separately: the
// orbital focus of the topmost link that has no orbit row of its own
// (normally the system's star; for a deferred parent, the deferred planet
// itself).
//
// Fail-closed: unknown body, body without an active orbit, a parent chain
// cycle, or a chain deeper than kMaxOrbitChainDepth all produce an actionable
// error and leave the outputs untouched. A chain that terminates at a body
// WITHOUT an orbit row is SUCCESS (that body is the anchor), including the
// deferred-parent case above.
bool build_orbit_chain(const Universe& universe, std::uint64_t body_id,
                       std::vector<KeplerElements>& chain_out,
                       std::uint64_t& anchor_body_id_out,
                       std::string& error_out) noexcept;

// Absolute position of `body_id` in its system's reference frame at
// `game_time_us` (game-time microseconds), in meters, on the inertial frame
// of the 3-1-3 construction. Requires the chain's anchor to be the system's
// star (type 'star'); any other anchor (e.g. a deferred parent planet) fails
// closed with an actionable diagnostic, because the anchor has no position
// of its own and the sum would not be a system-frame position.
//
// On success, position_out is the body's offset from the anchor star:
//   moon:    (moon offset from planet) + (planet offset from star)
//   planet:  (planet offset from star)
// accumulated bottom-up in build_orbit_chain order (fixed for
// bit-reproducibility across rebuilds). On failure, position_out is
// untouched.
bool absolute_body_position(const Universe& universe, std::uint64_t body_id,
                            std::int64_t game_time_us, Vec3d& position_out,
                            std::string& error_out) noexcept;

} // namespace kepler::sim