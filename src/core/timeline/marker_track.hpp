#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace daw::core::timeline {

// A named position on the beat timeline (e.g. "Verse", "Chorus"), for
// navigation only — no relation to the beat<->seconds math (that's
// TempoMap's job, Fase 7). Placed under Timeline rather than Tempo Map
// (where the original brief text mentioned "marker musicali") because it
// carries no tempo semantics of its own; see ARCHITECTURE.md Fase 8.
struct MusicalMarker {
    double beatPosition{0.0};
    std::string name;
};

// Editable, ordered set of musical markers. Unlike WarpMarkerTrack/TempoMap,
// a MarkerTrack has no minimum element count: zero markers is a perfectly
// valid timeline (there is no mapping to keep well-defined).
//
// Not realtime-safe: mutated by user edits off the audio thread, same
// convention as WarpMarkerTrack/TempoMap.
class MarkerTrack {
public:
    // Inserts a marker, keeping markers sorted by beatPosition. Returns its
    // resulting index.
    std::size_t insertMarker(MusicalMarker marker);

    // No-op if index is out of range.
    void removeMarker(std::size_t index);

    // Moves the marker at `index` to a new beat position, re-sorting if
    // that changes its order relative to the others. No-op if index is out
    // of range.
    void moveMarker(std::size_t index, double newBeatPosition);

    [[nodiscard]] std::size_t numMarkers() const noexcept { return markers_.size(); }
    [[nodiscard]] const MusicalMarker& marker(std::size_t index) const { return markers_[index]; }

private:
    void sortMarkers();

    std::vector<MusicalMarker> markers_;
};

}  // namespace daw::core::timeline
