#include "gui/arrangement/grid_snap.hpp"

#include "core/warping/warp_marker_track.hpp"

namespace daw::gui::arrangement {

using daw::core::tempo::TimeSignatureMap;
using daw::core::warping::WarpMarkerTrack;

double gridResolutionBeatsAt(double beats, const TimeSignatureMap& timeSignatureMap) {
    return 4.0 / static_cast<double>(timeSignatureMap.signatureAtBeat(beats).denominator);
}

double snapSecondsToGrid(double seconds, const SnapContext& snap) {
    if (!snap.enabled) {
        return seconds;
    }
    const double beats = snap.tempoMap.secondsToBeat(seconds);
    return snap.tempoMap.beatToSeconds(
        WarpMarkerTrack::snapToGrid(beats, gridResolutionBeatsAt(beats, snap.timeSignatureMap)));
}

double snapBeatsToGrid(double beats, const SnapContext& snap) {
    if (!snap.enabled) {
        return beats;
    }
    return WarpMarkerTrack::snapToGrid(beats, gridResolutionBeatsAt(beats, snap.timeSignatureMap));
}

}
