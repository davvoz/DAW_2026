#pragma once

#include <optional>
#include <vector>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "gui/waveform_editor/waveform_columns.hpp"

namespace daw::gui::waveform_editor {

class WaveformView {
public:

    // clipStartPositionBeats anchors the editor's clip-local beat axis (0 at the clip's first
    // sample) onto the song's beat timeline, so bar/beat lines line up with the project's actual
    // time signature at that point rather than an arbitrary local count. playheadSongBeats is the
    // transport position in song beats; pass std::nullopt when there's no loaded engine to track.
    bool drawEditable(const daw::core::clip::AudioSampleBuffer* buffer, double sourceDurationSeconds, double bpm,
                       std::vector<EditableWarpMarker>& markers,
                       const daw::core::tempo::TimeSignatureMap& timeSignatureMap, double clipStartPositionBeats,
                       std::optional<double> playheadSongBeats);

    void drawReadOnly(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds,
                       double playheadSeconds, bool isPlaying);
};

}
