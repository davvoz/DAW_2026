#pragma once

#include <cstddef>
#include <vector>

#include "core/tempo/tempo_point.hpp"

namespace daw::core::tempo {

// Editable, ordered set of tempo breakpoints defining the beat<->seconds
// mapping for the whole project. Anchored so that beat 0 always maps to
// second 0 (a project's timeline always starts there); tempo before the
// first point and after the last point extrapolates at that point's
// constant bpm. See ARCHITECTURE.md Fase 7 for why ramps interpolate bpm
// linearly in beats (closed-form log/exp conversion) rather than in time.
//
// Not realtime-safe: mutated by user edits off the audio thread, same
// convention as WarpMarkerTrack (Fase 4). A future Transport (Fase 8) will
// read from a stable, already-edited map, not mutate one mid-block.
class TempoMap {
public:
    // Starts with a single point at (beat 0, 120 BPM) — a valid constant
    // tempo covering the whole project.
    TempoMap();

    // Inserts a point, keeping points sorted by beatPosition. Returns its
    // resulting index.
    std::size_t insertPoint(TempoPoint point);

    // No-op if index is out of range, or if removing would leave zero
    // points (a TempoMap must always define a tempo everywhere).
    void removePoint(std::size_t index);

    // Moves the point at `index` to a new position, re-sorting if that
    // changes its order relative to the others. No-op if index is out of
    // range.
    void movePoint(std::size_t index, TempoPoint newPosition);

    [[nodiscard]] std::size_t numPoints() const noexcept { return points_.size(); }
    [[nodiscard]] const TempoPoint& point(std::size_t index) const { return points_[index]; }

    // Converts a beat position (1.0 beat = one quarter note) to elapsed
    // seconds since the project start, and back. Exact closed-form
    // conversion, O(number of tempo points).
    [[nodiscard]] double beatToSeconds(double beatPosition) const;
    [[nodiscard]] double secondsToBeat(double seconds) const;

    // Instantaneous tempo at `beatPosition`: the enclosing segment's own bpm
    // for a Jump curve, or the linearly-interpolated bpm for a Ramp curve
    // (same slope math as beatToSeconds's own segmentSeconds). Extrapolates
    // at the first/last point's bpm outside the map's own range, same
    // convention as beatToSeconds/secondsToBeat.
    [[nodiscard]] double bpmAtBeat(double beatPosition) const;

private:
    void sortPoints();

    std::vector<TempoPoint> points_;
};

}  // namespace daw::core::tempo
