#include "core/midi/midi_quantizer.hpp"

#include <algorithm>

#include "core/warping/warp_marker_track.hpp"

namespace daw::core::midi {

namespace {

double snapTowards(double position, double gridResolutionBeats, float strengthPercent) {
    const double target = daw::core::warping::WarpMarkerTrack::snapToGrid(position, gridResolutionBeats);
    const double t = std::clamp(strengthPercent, 0.0f, 100.0f) / 100.0;
    return position + (target - position) * t;
}

}  // namespace

void quantizeNotes(std::vector<MidiNoteEvent>& notes, const QuantizeSettings& settings) {
    if (settings.gridResolutionBeats <= 0.0) {
        return;
    }
    for (auto& note : notes) {
        const double newStart = snapTowards(note.startBeat, settings.gridResolutionBeats, settings.strengthPercent);
        if (settings.quantizeNoteEnds) {
            const double end = note.startBeat + note.durationBeats;
            const double newEnd = snapTowards(end, settings.gridResolutionBeats, settings.strengthPercent);
            note.durationBeats = newEnd - newStart;
        }
        note.startBeat = newStart;
    }
}

}  // namespace daw::core::midi
