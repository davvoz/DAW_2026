#pragma once

#include "core/warping/warp_marker_track.hpp"

namespace daw::core::looping {

// Computes the time-stretch ratio needed to make the audio content between
// [startBeat, endBeat) — as mapped by `track` — play back in exactly
// `targetDurationSeconds`: the core computation behind "elastic loop"
// (stretching a loop to fit a round number of bars, Ableton-style).
//
// Ratio convention matches TimeStretchParameters::stretchRatio (Fase 1/5):
// ratio = output duration / input (natural) duration, so ratio > 1 means
// the loop is being stretched to play *longer* than its natural length.
//
// Does NOT perform the stretch: applying it needs real clip audio in
// memory, which doesn't exist until Clip Engine (Fase 9) — the caller
// passes the returned ratio to an ITimeStretchAlgorithm once that exists,
// same boundary already respected for the algorithm itself in Fase 5.
//
// Returns 1.0 (identity, no stretch) if targetDurationSeconds or the
// region's natural duration is not positive — a degenerate request has no
// meaningful ratio, and 1.0 is the safe "do nothing" fallback.
[[nodiscard]] double computeElasticLoopStretchRatio(const daw::core::warping::WarpMarkerTrack& track,
                                                     double startBeat, double endBeat,
                                                     double targetDurationSeconds);

}  // namespace daw::core::looping
