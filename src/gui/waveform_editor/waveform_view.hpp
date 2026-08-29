#pragma once

#include <vector>

#include "core/clip/audio_sample_buffer.hpp"
#include "gui/waveform_editor/waveform_columns.hpp"

namespace daw::gui::waveform_editor {

// Renders an AudioSampleBuffer's waveform for the Clip Editor (Fase 14,
// terza parte). Ported from tools/gui_debug/main.cpp's
// drawSourceWaveformWithMarkers/drawRenderedWaveform (Fase 9), trimmed to
// "minimal functions": no numeric marker fields, no dual-panel
// stretch-ratio scale comparison (each panel auto-fits its own duration).
class WaveformView {
public:
    // Source (pre-warp) panel: a *warped* waveform (see
    // computeWarpedWaveformColumns()) laid out along a beat axis anchored to
    // the project's own tempo (`bpm`), matching Ableton's own Sample view —
    // the picture visually stretches/compresses as warp markers move,
    // instead of a fixed audio-time picture with markers sliding
    // independently over it. `bpm` is what defines the ruler (see
    // computeWarpEditorBeatRange()'s own doc comment for why it must NOT be
    // derived from `markers` itself). Click empty canvas to add a marker
    // (anchored to whatever audio-time the click's beat position currently
    // maps to — a no-op insertion until later dragged); drag a marker's
    // handle to change its beatPosition (audioTimeSeconds, the audio
    // content it anchors, never changes after creation — same mental model
    // as Ableton: you're deciding *when* a fixed point in the recording
    // should play, not picking a different point); right-click to remove it
    // (a minimum of 2 markers is always kept). No-op (draws an empty
    // canvas) if `buffer` is nullptr or has no frames. Returns true if
    // `markers` was actually modified this call (add/drag/remove) — the
    // caller uses this to mark its own clip dirty only on a real edit,
    // instead of on every frame the editor happens to be open.
    bool drawEditable(const daw::core::clip::AudioSampleBuffer* buffer, double sourceDurationSeconds, double bpm,
                       std::vector<EditableWarpMarker>& markers);

    // Rendered (post-warp) panel: read-only waveform + a moving playhead
    // line while `isPlaying`. This buffer is already the final,
    // already-time-stretched render (one sample per project-time instant),
    // so unlike drawEditable() its x-axis stays plain audio/project time —
    // there is no further warp mapping left to visualize.
    void drawReadOnly(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds,
                       double playheadSeconds, bool isPlaying);
};

}  // namespace daw::gui::waveform_editor
