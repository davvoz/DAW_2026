#pragma once

#include <vector>

#include "core/midi/midi_event.hpp"

namespace daw::core::midi {

struct QuantizeSettings {
    double gridResolutionBeats{0.25};  // e.g. 0.25 = 16th note
    float strengthPercent{100.0f};     // 0 = untouched, 100 = snapped exactly to the grid
    bool quantizeNoteEnds{false};      // also snap startBeat+durationBeats, adjusting durationBeats
};

// Snaps each note's startBeat toward the nearest grid line (see
// WarpMarkerTrack::snapToGrid(), Fase 4, reused here rather than
// duplicated), interpolated by `strengthPercent`. If `quantizeNoteEnds`,
// the note's end is snapped the same way and durationBeats is recomputed
// from it. No-op if `gridResolutionBeats <= 0` (same convention as
// snapToGrid()/nextQuantizedBeat()).
void quantizeNotes(std::vector<MidiNoteEvent>& notes, const QuantizeSettings& settings);

}  // namespace daw::core::midi
