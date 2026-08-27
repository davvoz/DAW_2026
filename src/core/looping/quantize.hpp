#pragma once

namespace daw::core::looping {

// Rounds `beatPosition` up to the next grid line at or after it (already
// on a grid line returns that same position, never waits a full extra
// grid step). Used for launch quantization ("wait for the next bar before
// this clip starts") and clip quantization (snapping an edit to "the next
// boundary", not "the nearest one") — the same computation for both call
// sites, kept in one place rather than duplicated.
//
// Deliberately distinct from WarpMarkerTrack::snapToGrid() (Fase 4), which
// rounds to the *nearest* grid line: launch quantization must never
// trigger earlier than requested, so "nearest" would be wrong here.
//
// Returns `beatPosition` unchanged if gridResolutionBeats <= 0.
[[nodiscard]] double nextQuantizedBeat(double beatPosition, double gridResolutionBeats) noexcept;

}  // namespace daw::core::looping
