#pragma once

#include <vector>

#include "core/clip/audio_sample_buffer.hpp"
#include "gui/waveform_editor/waveform_columns.hpp"

namespace daw::gui::waveform_editor {

class WaveformView {
public:

    bool drawEditable(const daw::core::clip::AudioSampleBuffer* buffer, double sourceDurationSeconds, double bpm,
                       std::vector<EditableWarpMarker>& markers);

    void drawReadOnly(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds,
                       double playheadSeconds, bool isPlaying);
};

}
