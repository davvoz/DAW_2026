#pragma once

#include <cstddef>
#include <vector>

#include "core/warping/warp_marker.hpp"
#include "core/warping/warp_mode.hpp"

namespace daw::core::warping {

// Editable, ordered set of warp markers mapping audio time <-> song time
// (beats), with piecewise-linear interpolation between adjacent markers —
// the same model Ableton Live uses (see ARCHITECTURE.md Fase 4, decisione
// 4). This is domain data, not a signal-processing algorithm: it lives in
// Core, not dsp/warping/, because a Clip (Fase 9) will own and serialize
// one of these, and Timeline/Automation will read it — the same reasoning
// that already put TempoMap/Timeline in Core rather than DSP.
//
// Not realtime-safe: mutated by user edits (or by seeding results from
// OnsetDetector/BpmEstimator) off the audio thread. A future warp graph
// node (Fase 5+, once ITimeStretchAlgorithm has a concrete implementation)
// will read from a stable, already-edited track, not mutate one mid-block.
class WarpMarkerTrack {
public:
    // Starts with two default markers at (0s, 0 beats) and (1s, 1 beat) —
    // an identity mapping at 60 BPM — so the track is always in a valid,
    // usable state with at least two markers.
    WarpMarkerTrack();

    // Inserts a marker, keeping markers sorted by audioTimeSeconds. Returns
    // its resulting index.
    std::size_t insertMarker(WarpMarker marker);

    // No-op if index is out of range, or if removing would leave fewer
    // than 2 markers (the minimum needed to define a mapping).
    void removeMarker(std::size_t index);

    // Moves the marker at `index` to a new position, re-sorting if that
    // changes its order relative to the others. No-op if index is out of
    // range.
    void moveMarker(std::size_t index, WarpMarker newPosition);

    // Replaces the entire marker list in one step, sorting once. Unlike
    // committing via repeated moveMarker()/insertMarker() calls at fixed
    // indices, this never re-sorts *between* individual writes — a caller
    // holding its own editable, index-addressed copy of the markers (e.g.
    // a GUI drag list, see gui/waveform_editor/waveform_view.hpp's
    // EditableWarpMarker) and committing it back with per-index
    // moveMarker() calls corrupts data as soon as two markers cross order
    // mid-edit, because moveMarker()'s own re-sort shifts what each
    // subsequent index refers to. No-op if markers.size() < 2 (this
    // class's own minimum-markers invariant) — a caller is expected to
    // never let its own list shrink below 2 (see WaveformView::drawEditable,
    // which refuses to remove a marker past that floor).
    void setMarkers(std::vector<WarpMarker> markers);

    [[nodiscard]] std::size_t numMarkers() const noexcept { return markers_.size(); }
    [[nodiscard]] const WarpMarker& marker(std::size_t index) const { return markers_[index]; }

    // Piecewise-linear mapping. Beyond the first/last marker, extrapolates
    // linearly using that end's segment slope rather than clamping — a
    // position before the clip start or after its last marker still needs
    // a defined, continuous mapping.
    [[nodiscard]] double audioTimeToBeat(double audioTimeSeconds) const;
    [[nodiscard]] double beatToAudioTime(double beatPosition) const;

    // Rounds `beatPosition` to the nearest multiple of `gridResolutionBeats`
    // (e.g. 0.25 for a 16th-note grid when the beat unit is a quarter
    // note). Returns `beatPosition` unchanged if gridResolutionBeats <= 0.
    [[nodiscard]] static double snapToGrid(double beatPosition, double gridResolutionBeats);

    // Which stretch algorithm mode a Clip using this track should request
    // (Fase 5+); not used by this class itself.
    WarpMode stretchMode{WarpMode::Complex};

private:
    void sortMarkers();

    std::vector<WarpMarker> markers_;
};

}  // namespace daw::core::warping
