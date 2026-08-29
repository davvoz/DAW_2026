#include "core/warping/warp_marker_track.hpp"

#include <algorithm>
#include <cmath>

namespace daw::core::warping {

WarpMarkerTrack::WarpMarkerTrack() {
    markers_.push_back(WarpMarker{0.0, 0.0});
    markers_.push_back(WarpMarker{1.0, 1.0});
}

void WarpMarkerTrack::sortMarkers() {
    std::sort(markers_.begin(), markers_.end(),
              [](const WarpMarker& a, const WarpMarker& b) { return a.audioTimeSeconds < b.audioTimeSeconds; });
}

std::size_t WarpMarkerTrack::insertMarker(WarpMarker marker) {
    markers_.push_back(marker);
    sortMarkers();
    const auto it = std::find_if(markers_.begin(), markers_.end(), [&](const WarpMarker& m) {
        return m.audioTimeSeconds == marker.audioTimeSeconds && m.beatPosition == marker.beatPosition;
    });
    return static_cast<std::size_t>(it - markers_.begin());
}

void WarpMarkerTrack::removeMarker(std::size_t index) {
    if (index >= markers_.size() || markers_.size() <= 2) {
        return;
    }
    markers_.erase(markers_.begin() + static_cast<std::ptrdiff_t>(index));
}

void WarpMarkerTrack::moveMarker(std::size_t index, WarpMarker newPosition) {
    if (index >= markers_.size()) {
        return;
    }
    markers_[index] = newPosition;
    sortMarkers();
}

void WarpMarkerTrack::setMarkers(std::vector<WarpMarker> markers) {
    if (markers.size() < 2) {
        return;
    }
    markers_ = std::move(markers);
    sortMarkers();
}

double WarpMarkerTrack::audioTimeToBeat(double audioTimeSeconds) const {
    std::size_t segmentStart = markers_.size() - 2;  // default: last segment (extrapolate past the end)
    for (std::size_t i = 0; i + 1 < markers_.size(); ++i) {
        if (audioTimeSeconds <= markers_[i + 1].audioTimeSeconds) {
            segmentStart = i;
            break;
        }
    }
    const WarpMarker& a = markers_[segmentStart];
    const WarpMarker& b = markers_[segmentStart + 1];
    const double audioSpan = b.audioTimeSeconds - a.audioTimeSeconds;
    const double t = audioSpan != 0.0 ? (audioTimeSeconds - a.audioTimeSeconds) / audioSpan : 0.0;
    return a.beatPosition + t * (b.beatPosition - a.beatPosition);
}

double WarpMarkerTrack::beatToAudioTime(double beatPosition) const {
    std::size_t segmentStart = markers_.size() - 2;  // default: last segment (extrapolate past the end)
    for (std::size_t i = 0; i + 1 < markers_.size(); ++i) {
        if (beatPosition <= markers_[i + 1].beatPosition) {
            segmentStart = i;
            break;
        }
    }
    const WarpMarker& a = markers_[segmentStart];
    const WarpMarker& b = markers_[segmentStart + 1];
    const double beatSpan = b.beatPosition - a.beatPosition;
    const double t = beatSpan != 0.0 ? (beatPosition - a.beatPosition) / beatSpan : 0.0;
    return a.audioTimeSeconds + t * (b.audioTimeSeconds - a.audioTimeSeconds);
}

double WarpMarkerTrack::snapToGrid(double beatPosition, double gridResolutionBeats) {
    if (gridResolutionBeats <= 0.0) {
        return beatPosition;
    }
    return std::round(beatPosition / gridResolutionBeats) * gridResolutionBeats;
}

}  // namespace daw::core::warping
