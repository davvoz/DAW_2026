#pragma once

#include <span>
#include <vector>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::gui::waveform_editor {

struct WaveformColumn {
    float minSample{0.0f};
    float maxSample{0.0f};
    bool hasSamples{false};
};

// Downsamples `samples` into `pixelWidth` columns, each holding the min/max
// sample value across the frames that map to it — "see the gross shape,
// not precise values" (tests are what verify precise values elsewhere).
// Pure, no ImGui dependency (this specific function doesn't even need
// AudioSampleBuffer — see computeWarpedWaveformColumns() below for the one
// that does), so it stays testable without a display — same principle as
// piano_roll_grid.hpp (Fase 14). Ported from
// tools/gui_debug/main.cpp's drawWaveformLine() (Fase 9), which called this
// same downsampling inline.
//
// Returns an empty vector if `pixelWidth <= 0`; returns `pixelWidth`
// columns with `hasSamples == false` if `samples` is empty.
[[nodiscard]] std::vector<WaveformColumn> computeWaveformColumns(std::span<const float> samples, int pixelWidth);

// A warp marker being edited in the GUI, kept as plain doubles rather than
// daw::core::warping::WarpMarker/WarpMarkerTrack directly. WarpMarkerTrack
// keeps itself sorted by audioTimeSeconds and re-sorts on moveMarker() if a
// drag crosses another marker — exactly the kind of mid-drag reordering
// that (see PianoRollView, Fase 14 prima parte) silently reassigns which
// marker an in-progress ImGui drag is attached to, since markers are
// addressed by vector index for the duration of a drag. Editing a plain,
// caller-owned list instead and committing to a WarpMarkerTrack only once
// (at Render time) avoids this — the same fix already applied to
// MidiClip's notes.
//
// Invariant the GUI must maintain (not enforced by this struct itself, see
// WaveformView::drawEditable): `audioTimeSeconds` is fixed once a marker is
// created — it identifies *which point in the source recording* this
// marker anchors (typically a transient), matching how Ableton's own warp
// markers work: dragging a marker changes *when* (which beat) that fixed
// audio point should play, never *which* audio point it refers to. Callers
// must also keep the list ordered so that `audioTimeSeconds` and
// `beatPosition` increase together (both functions below assume this — an
// earlier design let a drag change `audioTimeSeconds` directly instead,
// which both contradicted this real-world mental model and made the two
// orderings able to diverge).
struct EditableWarpMarker {
    double audioTimeSeconds{0.0};
    double beatPosition{0.0};
};

// Piecewise-linear beat<->audio-time mapping over `markers`, evaluated the
// same way as daw::core::warping::WarpMarkerTrack's own
// audioTimeToBeat()/beatToAudioTime() (segment lookup + linear
// interpolation, extrapolating past either end using that end's own
// segment slope) — duplicated here rather than reused because
// WarpMarkerTrack operates on its own type and keeps itself sorted by
// re-sorting in place, which is exactly what EditableWarpMarker's own doc
// comment above explains the GUI must avoid during an active drag.
//
// Precondition: `markers.size() >= 2`, sorted by ascending
// `audioTimeSeconds` with `beatPosition` ascending in the same order — the
// segment search below walks the array by index, not by value, so an
// unsorted or index/value-mismatched input silently picks the wrong
// segment. The GUI's own editable marker list is deliberately kept in
// insertion order, not sorted (again, index stability during a drag), so a
// caller reading that list must pass a freshly sorted *copy* into these
// functions, never the list itself; see WaveformView::drawEditable, the
// only caller today.
[[nodiscard]] double warpAudioTimeToBeat(std::span<const EditableWarpMarker> markers, double audioTimeSeconds);
[[nodiscard]] double warpBeatToAudioTime(std::span<const EditableWarpMarker> markers, double beatPosition);

// Warped waveform columns for the Clip Editor's source panel: like
// computeWaveformColumns(), but each of the `pixelWidth` columns covers a
// beat range (not a uniform slice of the buffer) — column `px` spans beats
// [minBeat + px/pixelWidth*totalBeats, minBeat + (px+1)/pixelWidth*totalBeats),
// mapped to audio-time via warpBeatToAudioTime() before sampling
// `buffer`'s min/max. This is what makes the displayed waveform visually
// stretch/compress as warp markers move, the same way Ableton's own Sample
// view does — the x-axis is beat time (what warp markers are dragged
// along), not raw audio time.
//
// Same sortedness precondition on `markers` as warpBeatToAudioTime() above.
// Returns `pixelWidth` columns with `hasSamples == false` if `buffer` has
// no frames, `totalBeats <= 0`, or `pixelWidth <= 0`.
[[nodiscard]] std::vector<WaveformColumn> computeWarpedWaveformColumns(
    const daw::core::clip::AudioSampleBuffer& buffer, std::span<const EditableWarpMarker> markers, double minBeat,
    double totalBeats, int pixelWidth);

// The Clip Editor's warp beat ruler: [0, sourceDurationSeconds * bpm / 60].
// Deliberately takes no `markers` parameter — an earlier version derived
// this range from the *current* warp mapping itself
// (warpAudioTimeToBeat(markers, 0)/warpAudioTimeToBeat(markers,
// sourceDurationSeconds)). For a two-marker clip (the ordinary starting
// state — a fresh AudioClip's WarpMarkerTrack always has exactly two), that
// range scales *exactly* with whichever marker defines it, so a dragged
// marker's own on-screen fraction stayed mathematically constant no matter
// where it was dropped: the ruler rescaled itself by the same factor as the
// edit, canceling out any visible movement. Real DAWs don't have this
// problem because the beat ruler is anchored to the *song's* tempo grid,
// not recomputed from a clip's own warp markers — `bpm` (the project's
// tempo) is what breaks the feedback loop here the same way.
struct WarpEditorBeatRange {
    double minBeat{0.0};
    double totalBeats{0.0};
};
[[nodiscard]] WarpEditorBeatRange computeWarpEditorBeatRange(double sourceDurationSeconds, double bpm);

}  // namespace daw::gui::waveform_editor
