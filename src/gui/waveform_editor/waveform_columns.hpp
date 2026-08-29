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

[[nodiscard]] std::vector<WaveformColumn> computeWaveformColumns(std::span<const float> samples, int pixelWidth);

struct EditableWarpMarker {
    double audioTimeSeconds{0.0};
    double beatPosition{0.0};
};

[[nodiscard]] double warpAudioTimeToBeat(std::span<const EditableWarpMarker> markers, double audioTimeSeconds);
[[nodiscard]] double warpBeatToAudioTime(std::span<const EditableWarpMarker> markers, double beatPosition);

[[nodiscard]] std::vector<WaveformColumn> computeWarpedWaveformColumns(
    const daw::core::clip::AudioSampleBuffer& buffer, std::span<const EditableWarpMarker> markers, double minBeat,
    double totalBeats, int pixelWidth);

struct WarpEditorBeatRange {
    double minBeat{0.0};
    double totalBeats{0.0};
};
[[nodiscard]] WarpEditorBeatRange computeWarpEditorBeatRange(double sourceDurationSeconds, double bpm);

}
