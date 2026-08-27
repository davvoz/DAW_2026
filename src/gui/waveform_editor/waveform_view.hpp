#pragma once

#include <vector>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::gui::waveform_editor {

// A warp marker being edited in the GUI, kept as plain doubles rather than
// daw::core::warping::WarpMarker/WarpMarkerTrack directly. WarpMarkerTrack
// keeps itself sorted by audioTimeSeconds and re-sorts on moveMarker() if a
// drag crosses another marker — exactly the kind of mid-drag reordering
// that (see PianoRollView, Fase 14 prima parte) silently reassigns which
// marker an in-progress ImGui drag is attached to, since markers are
// addressed by vector index for the duration of a drag. Editing a plain,
// caller-owned list instead and committing to a WarpMarkerTrack only once
// (at Render time) avoids this — the same fix already applied to
// MidiClip's notes, and in fact the exact pattern tools/gui_debug/main.cpp
// already used (its own separate ui.warpMarkers list, converted to a
// WarpMarkerTrack only inside its Render handler).
struct EditableWarpMarker {
    double audioTimeSeconds{0.0};
    double beatPosition{0.0};
};

// Renders an AudioSampleBuffer's waveform for the Clip Editor (Fase 14,
// terza parte). Ported from tools/gui_debug/main.cpp's
// drawSourceWaveformWithMarkers/drawRenderedWaveform (Fase 9), trimmed to
// "minimal functions": no numeric marker fields, no dual-panel
// stretch-ratio scale comparison (each panel auto-fits its own duration).
class WaveformView {
public:
    // Source (pre-warp) panel: waveform + draggable/addable/removable warp
    // markers, same interaction vocabulary as PianoRollView — click empty
    // canvas to add a marker (beatPosition computed from `bpm`, t*bpm/60),
    // drag a marker's handle to change its audioTimeSeconds, right-click to
    // remove it (a minimum of 2 markers is always kept). No-op (draws an
    // empty canvas) if `buffer` is nullptr.
    void drawEditable(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds, float bpm,
                       std::vector<EditableWarpMarker>& markers);

    // Rendered (post-warp) panel: read-only waveform + a moving playhead
    // line while `isPlaying`.
    void drawReadOnly(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds,
                       double playheadSeconds, bool isPlaying);
};

}  // namespace daw::gui::waveform_editor
