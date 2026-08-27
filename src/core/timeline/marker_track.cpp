#include "core/timeline/marker_track.hpp"

#include <algorithm>

namespace daw::core::timeline {

void MarkerTrack::sortMarkers() {
    std::sort(markers_.begin(), markers_.end(),
              [](const MusicalMarker& a, const MusicalMarker& b) { return a.beatPosition < b.beatPosition; });
}

std::size_t MarkerTrack::insertMarker(MusicalMarker marker) {
    markers_.push_back(marker);
    sortMarkers();
    const auto it = std::find_if(markers_.begin(), markers_.end(), [&](const MusicalMarker& m) {
        return m.beatPosition == marker.beatPosition && m.name == marker.name;
    });
    return static_cast<std::size_t>(it - markers_.begin());
}

void MarkerTrack::removeMarker(std::size_t index) {
    if (index >= markers_.size()) {
        return;
    }
    markers_.erase(markers_.begin() + static_cast<std::ptrdiff_t>(index));
}

void MarkerTrack::moveMarker(std::size_t index, double newBeatPosition) {
    if (index >= markers_.size()) {
        return;
    }
    markers_[index].beatPosition = newBeatPosition;
    sortMarkers();
}

}  // namespace daw::core::timeline
