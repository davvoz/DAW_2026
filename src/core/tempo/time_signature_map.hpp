#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/tempo/time_signature.hpp"

namespace daw::core::tempo {

// Editable, ordered set of time signature changes, each holding from its
// `barIndex` until the next change (or the end of the project). Anchored so
// bar 0 / beat 0 always coincide (same convention as TempoMap); a signature
// before the first stored point extrapolates backward using that point's
// values, and past the last point it holds constant — same extrapolation
// rule already used by TempoMap and WarpMarkerTrack.
//
// `MusicalPosition::beatInBar`/`tick` are always expressed in quarter-note
// units (the project-wide beat convention, decisione 1 di Fase 7), even
// under signatures like 6/8: the GUI (Fase 14) is responsible for
// presenting a signature-appropriate beat count, this class does not.
//
// Not realtime-safe: mutated by user edits off the audio thread, same
// convention as TempoMap/WarpMarkerTrack.
class TimeSignatureMap {
public:
    // Starts with a single point at (bar 0, 4/4).
    TimeSignatureMap();

    // Inserts a point, keeping points sorted by barIndex. Returns its
    // resulting index.
    std::size_t insertPoint(TimeSignaturePoint point);

    // No-op if index is out of range, or if removing would leave zero
    // points.
    void removePoint(std::size_t index);

    [[nodiscard]] std::size_t numPoints() const noexcept { return points_.size(); }
    [[nodiscard]] const TimeSignaturePoint& point(std::size_t index) const { return points_[index]; }

    [[nodiscard]] MusicalPosition beatToMusicalPosition(double beatPosition) const;
    [[nodiscard]] double musicalPositionToBeat(const MusicalPosition& position) const;

private:
    void sortPoints();

    std::vector<TimeSignaturePoint> points_;
};

}  // namespace daw::core::tempo
