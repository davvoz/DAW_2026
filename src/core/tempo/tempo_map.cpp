#include "core/tempo/tempo_map.hpp"

#include <algorithm>
#include <cmath>

namespace daw::core::tempo {
namespace {

// Elapsed seconds from `a.beatPosition` over the first `beatSpanIntoSegment`
// beats of the segment [a, b). For a Ramp segment, bpm varies linearly in
// beats, so this integrates 60/bpm(x) dx in closed form (see
// ARCHITECTURE.md Fase 7, decisione 2).
double segmentSeconds(const TempoPoint& a, const TempoPoint& b, double beatSpanIntoSegment) {
    if (a.curveToNext == TempoCurveType::Jump || beatSpanIntoSegment == 0.0) {
        return beatSpanIntoSegment * 60.0 / a.bpm;
    }
    const double fullSpan = b.beatPosition - a.beatPosition;
    if (fullSpan <= 0.0) {
        return 0.0;
    }
    const double slope = (b.bpm - a.bpm) / fullSpan;
    if (slope == 0.0) {
        return beatSpanIntoSegment * 60.0 / a.bpm;
    }
    const double bpmAtEnd = a.bpm + slope * beatSpanIntoSegment;
    return (60.0 / slope) * std::log(bpmAtEnd / a.bpm);
}

// Inverse of segmentSeconds: how many beats into the segment elapse over
// `secondsIntoSegment` seconds.
double segmentBeatsForSeconds(const TempoPoint& a, const TempoPoint& b, double secondsIntoSegment) {
    if (a.curveToNext == TempoCurveType::Jump) {
        return secondsIntoSegment * a.bpm / 60.0;
    }
    const double fullSpan = b.beatPosition - a.beatPosition;
    if (fullSpan <= 0.0) {
        return 0.0;
    }
    const double slope = (b.bpm - a.bpm) / fullSpan;
    if (slope == 0.0) {
        return secondsIntoSegment * a.bpm / 60.0;
    }
    const double bpmAtBeat = a.bpm * std::exp(secondsIntoSegment * slope / 60.0);
    return (bpmAtBeat - a.bpm) / slope;
}

}  // namespace

TempoMap::TempoMap() {
    points_.push_back(TempoPoint{0.0, 120.0, TempoCurveType::Jump});
}

void TempoMap::sortPoints() {
    std::sort(points_.begin(), points_.end(),
              [](const TempoPoint& a, const TempoPoint& b) { return a.beatPosition < b.beatPosition; });
}

std::size_t TempoMap::insertPoint(TempoPoint point) {
    points_.push_back(point);
    sortPoints();
    const auto it = std::find_if(points_.begin(), points_.end(), [&](const TempoPoint& p) {
        return p.beatPosition == point.beatPosition && p.bpm == point.bpm;
    });
    return static_cast<std::size_t>(it - points_.begin());
}

void TempoMap::removePoint(std::size_t index) {
    if (index >= points_.size() || points_.size() <= 1) {
        return;
    }
    points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(index));
}

void TempoMap::movePoint(std::size_t index, TempoPoint newPosition) {
    if (index >= points_.size()) {
        return;
    }
    points_[index] = newPosition;
    sortPoints();
}

double TempoMap::beatToSeconds(double beatPosition) const {
    const TempoPoint& p0 = points_.front();
    if (beatPosition <= p0.beatPosition) {
        return beatPosition * 60.0 / p0.bpm;
    }

    double accumSeconds = p0.beatPosition * 60.0 / p0.bpm;
    for (std::size_t i = 0; i + 1 < points_.size(); ++i) {
        const TempoPoint& a = points_[i];
        const TempoPoint& b = points_[i + 1];
        if (beatPosition <= b.beatPosition) {
            return accumSeconds + segmentSeconds(a, b, beatPosition - a.beatPosition);
        }
        accumSeconds += segmentSeconds(a, b, b.beatPosition - a.beatPosition);
    }

    const TempoPoint& last = points_.back();
    return accumSeconds + (beatPosition - last.beatPosition) * 60.0 / last.bpm;
}

double TempoMap::secondsToBeat(double seconds) const {
    const TempoPoint& p0 = points_.front();
    const double secondsAtP0 = p0.beatPosition * 60.0 / p0.bpm;
    if (seconds <= secondsAtP0) {
        return seconds * p0.bpm / 60.0;
    }

    double accumSeconds = secondsAtP0;
    for (std::size_t i = 0; i + 1 < points_.size(); ++i) {
        const TempoPoint& a = points_[i];
        const TempoPoint& b = points_[i + 1];
        const double fullSegmentSeconds = segmentSeconds(a, b, b.beatPosition - a.beatPosition);
        if (seconds <= accumSeconds + fullSegmentSeconds) {
            return a.beatPosition + segmentBeatsForSeconds(a, b, seconds - accumSeconds);
        }
        accumSeconds += fullSegmentSeconds;
    }

    const TempoPoint& last = points_.back();
    return last.beatPosition + (seconds - accumSeconds) * last.bpm / 60.0;
}

double TempoMap::bpmAtBeat(double beatPosition) const {
    const TempoPoint& p0 = points_.front();
    if (beatPosition <= p0.beatPosition) {
        return p0.bpm;
    }

    for (std::size_t i = 0; i + 1 < points_.size(); ++i) {
        const TempoPoint& a = points_[i];
        const TempoPoint& b = points_[i + 1];
        // Strict '<', not '<=': a point's own bpm takes effect starting
        // exactly at its own beatPosition (a Jump *at* beat 4 means the new
        // tempo is already in effect at beat 4, not the old one ending) —
        // landing exactly on `b` falls through to the next iteration, where
        // `b` becomes `a` and its own bpm is returned by that branch (or by
        // the final points_.back().bpm fallback if `b` is the last point).
        if (beatPosition < b.beatPosition) {
            if (a.curveToNext == TempoCurveType::Jump) {
                return a.bpm;
            }
            const double fullSpan = b.beatPosition - a.beatPosition;
            if (fullSpan <= 0.0) {
                return a.bpm;
            }
            const double slope = (b.bpm - a.bpm) / fullSpan;
            return a.bpm + slope * (beatPosition - a.beatPosition);
        }
    }

    return points_.back().bpm;
}

}  // namespace daw::core::tempo
