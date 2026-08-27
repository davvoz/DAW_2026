#include "core/tempo/time_signature_map.hpp"

#include <algorithm>
#include <cmath>

namespace daw::core::tempo {
namespace {

// The signature segment that contains bar `bar`: the bar where the segment
// starts, the beat offset at that bar, and the beatsPerBar governing it.
struct BarSegment {
    std::int64_t barIndex{0};
    double beatAtStart{0.0};
    double beatsPerBar{4.0};
};

BarSegment segmentForBar(const std::vector<TimeSignaturePoint>& points, std::int64_t bar) {
    const TimeSignaturePoint& p0 = points.front();
    if (bar <= p0.barIndex) {
        return BarSegment{0, 0.0, p0.beatsPerBar()};
    }

    std::int64_t segBar = p0.barIndex;
    double segBeat = static_cast<double>(p0.barIndex) * p0.beatsPerBar();
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const TimeSignaturePoint& a = points[i];
        const TimeSignaturePoint& b = points[i + 1];
        if (bar <= b.barIndex) {
            return BarSegment{segBar, segBeat, a.beatsPerBar()};
        }
        segBeat += static_cast<double>(b.barIndex - a.barIndex) * a.beatsPerBar();
        segBar = b.barIndex;
    }
    return BarSegment{segBar, segBeat, points.back().beatsPerBar()};
}

}  // namespace

TimeSignatureMap::TimeSignatureMap() {
    points_.push_back(TimeSignaturePoint{0, 4, 4});
}

void TimeSignatureMap::sortPoints() {
    std::sort(points_.begin(), points_.end(),
              [](const TimeSignaturePoint& a, const TimeSignaturePoint& b) { return a.barIndex < b.barIndex; });
}

std::size_t TimeSignatureMap::insertPoint(TimeSignaturePoint point) {
    points_.push_back(point);
    sortPoints();
    const auto it = std::find_if(points_.begin(), points_.end(),
                                  [&](const TimeSignaturePoint& p) { return p.barIndex == point.barIndex; });
    return static_cast<std::size_t>(it - points_.begin());
}

void TimeSignatureMap::removePoint(std::size_t index) {
    if (index >= points_.size() || points_.size() <= 1) {
        return;
    }
    points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(index));
}

void TimeSignatureMap::movePoint(std::size_t index, TimeSignaturePoint newPosition) {
    if (index >= points_.size()) {
        return;
    }
    points_[index] = newPosition;
    sortPoints();
}

MusicalPosition TimeSignatureMap::beatToMusicalPosition(double beatPosition) const {
    const TimeSignaturePoint& p0 = points_.front();
    const double beatAtP0 = static_cast<double>(p0.barIndex) * p0.beatsPerBar();

    std::int64_t segmentBar = 0;
    double segmentBeat = 0.0;
    double bpb = p0.beatsPerBar();

    if (beatPosition > beatAtP0) {
        segmentBar = p0.barIndex;
        segmentBeat = beatAtP0;
        bpb = p0.beatsPerBar();
        for (std::size_t i = 0; i + 1 < points_.size(); ++i) {
            const TimeSignaturePoint& a = points_[i];
            const TimeSignaturePoint& b = points_[i + 1];
            const double segSpanBeats = static_cast<double>(b.barIndex - a.barIndex) * a.beatsPerBar();
            if (beatPosition <= segmentBeat + segSpanBeats) {
                break;
            }
            segmentBeat += segSpanBeats;
            segmentBar = b.barIndex;
            bpb = b.beatsPerBar();
        }
    }

    const double beatsIntoSegment = beatPosition - segmentBeat;
    const auto barsIntoSegment = static_cast<std::int64_t>(std::floor(beatsIntoSegment / bpb));
    const std::int64_t bar = segmentBar + barsIntoSegment;
    const double beatIntoBar = beatsIntoSegment - static_cast<double>(barsIntoSegment) * bpb;

    auto beatIndex = static_cast<std::uint32_t>(std::floor(beatIntoBar));
    const double frac = beatIntoBar - static_cast<double>(beatIndex);
    auto tick = static_cast<std::uint32_t>(std::llround(frac * static_cast<double>(kTicksPerBeat)));

    // Rounding can push `tick` up to kTicksPerBeat itself (e.g. frac ==
    // 0.9999999999999 rounds to 960/960), which would violate the documented
    // [0, kTicksPerBeat) invariant. Carry the overflow into beatIndex, and
    // from there into bar, the same way a carry ripples through any
    // fixed-radix position.
    if (tick >= kTicksPerBeat) {
        tick = 0;
        ++beatIndex;
    }
    std::int64_t finalBar = bar;
    if (static_cast<double>(beatIndex) >= bpb) {
        beatIndex = 0;
        ++finalBar;
    }
    return MusicalPosition{finalBar, beatIndex, tick};
}

TimeSignaturePoint TimeSignatureMap::signatureAtBeat(double beatPosition) const {
    const MusicalPosition pos = beatToMusicalPosition(beatPosition);
    const TimeSignaturePoint* governing = &points_.front();
    for (const auto& p : points_) {
        if (p.barIndex > pos.bar) {
            break;
        }
        governing = &p;
    }
    return *governing;
}

double TimeSignatureMap::musicalPositionToBeat(const MusicalPosition& position) const {
    const BarSegment seg = segmentForBar(points_, position.bar);
    const double beatOffsetInSegment = static_cast<double>(position.bar - seg.barIndex) * seg.beatsPerBar;
    const double tickFraction = static_cast<double>(position.tick) / static_cast<double>(kTicksPerBeat);
    return seg.beatAtStart + beatOffsetInSegment + static_cast<double>(position.beatInBar) + tickFraction;
}

}  // namespace daw::core::tempo
