#include "gui/waveform_editor/waveform_columns.hpp"

#include <algorithm>

namespace daw::gui::waveform_editor {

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
