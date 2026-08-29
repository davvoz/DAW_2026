#include "gui/waveform_editor/waveform_columns.hpp"

#include <algorithm>
#include <cstddef>

namespace daw::gui::waveform_editor {

double warpAudioTimeToBeat(std::span<const EditableWarpMarker> markers, double audioTimeSeconds) {
    std::size_t segmentStart = markers.size() - 2;  // default: last segment (extrapolate past the end)
    for (std::size_t i = 0; i + 1 < markers.size(); ++i) {
        if (audioTimeSeconds <= markers[i + 1].audioTimeSeconds) {
            segmentStart = i;
            break;
        }
    }
    const EditableWarpMarker& a = markers[segmentStart];
    const EditableWarpMarker& b = markers[segmentStart + 1];
    const double audioSpan = b.audioTimeSeconds - a.audioTimeSeconds;
    const double t = audioSpan != 0.0 ? (audioTimeSeconds - a.audioTimeSeconds) / audioSpan : 0.0;
    return a.beatPosition + t * (b.beatPosition - a.beatPosition);
}

double warpBeatToAudioTime(std::span<const EditableWarpMarker> markers, double beatPosition) {
    std::size_t segmentStart = markers.size() - 2;  // default: last segment (extrapolate past the end)
    for (std::size_t i = 0; i + 1 < markers.size(); ++i) {
        if (beatPosition <= markers[i + 1].beatPosition) {
            segmentStart = i;
            break;
        }
    }
    const EditableWarpMarker& a = markers[segmentStart];
    const EditableWarpMarker& b = markers[segmentStart + 1];
    const double beatSpan = b.beatPosition - a.beatPosition;
    const double t = beatSpan != 0.0 ? (beatPosition - a.beatPosition) / beatSpan : 0.0;
    return a.audioTimeSeconds + t * (b.audioTimeSeconds - a.audioTimeSeconds);
}

std::vector<WaveformColumn> computeWarpedWaveformColumns(const daw::core::clip::AudioSampleBuffer& buffer,
                                                          std::span<const EditableWarpMarker> markers, double minBeat,
                                                          double totalBeats, int pixelWidth) {
    if (pixelWidth <= 0) {
        return {};
    }
    std::vector<WaveformColumn> columns(static_cast<std::size_t>(pixelWidth));
    const std::size_t totalFrames = buffer.numFrames();
    if (totalFrames == 0 || totalBeats <= 0.0 || markers.size() < 2) {
        return columns;
    }
    const std::span<const float> samples = buffer.channels[0];
    const double sampleRate = buffer.sampleRate;

    for (int px = 0; px < pixelWidth; ++px) {
        const double beatStart = minBeat + static_cast<double>(px) / pixelWidth * totalBeats;
        const double beatEnd = minBeat + static_cast<double>(px + 1) / pixelWidth * totalBeats;
        const double audioStartSeconds = warpBeatToAudioTime(markers, beatStart);
        const double audioEndSeconds = warpBeatToAudioTime(markers, beatEnd);

        const auto startFrame = static_cast<std::size_t>(
            std::clamp(audioStartSeconds * sampleRate, 0.0, static_cast<double>(totalFrames)));
        const auto endFrame = static_cast<std::size_t>(
            std::clamp(audioEndSeconds * sampleRate, 0.0, static_cast<double>(totalFrames)));

        WaveformColumn column;
        for (std::size_t frame = startFrame; frame < endFrame && frame < totalFrames; ++frame) {
            if (!column.hasSamples) {
                column.minSample = samples[frame];
                column.maxSample = samples[frame];
                column.hasSamples = true;
            } else {
                column.minSample = std::min(column.minSample, samples[frame]);
                column.maxSample = std::max(column.maxSample, samples[frame]);
            }
        }
        columns[static_cast<std::size_t>(px)] = column;
    }
    return columns;
}

WarpEditorBeatRange computeWarpEditorBeatRange(double sourceDurationSeconds, double bpm) {
    const double totalBeats = std::max(0.0, sourceDurationSeconds) * std::max(0.0, bpm) / 60.0;
    return WarpEditorBeatRange{0.0, totalBeats};
}

std::vector<WaveformColumn> computeWaveformColumns(std::span<const float> samples, int pixelWidth) {
    if (pixelWidth <= 0) {
        return {};
    }
    std::vector<WaveformColumn> columns(static_cast<std::size_t>(pixelWidth));
    const std::size_t totalFrames = samples.size();
    if (totalFrames == 0) {
        return columns;
    }

    for (int px = 0; px < pixelWidth; ++px) {
        const auto startFrame =
            static_cast<std::size_t>(static_cast<double>(px) / pixelWidth * static_cast<double>(totalFrames));
        const auto endFrame =
            static_cast<std::size_t>(static_cast<double>(px + 1) / pixelWidth * static_cast<double>(totalFrames));

        WaveformColumn column;
        for (std::size_t frame = startFrame; frame < endFrame && frame < totalFrames; ++frame) {
            if (!column.hasSamples) {
                column.minSample = samples[frame];
                column.maxSample = samples[frame];
                column.hasSamples = true;
            } else {
                column.minSample = std::min(column.minSample, samples[frame]);
                column.maxSample = std::max(column.maxSample, samples[frame]);
            }
        }
        columns[static_cast<std::size_t>(px)] = column;
    }
    return columns;
}

}  // namespace daw::gui::waveform_editor
