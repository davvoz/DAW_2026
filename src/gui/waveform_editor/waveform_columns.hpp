#pragma once

#include <span>
#include <vector>

namespace daw::gui::waveform_editor {

struct WaveformColumn {
    float minSample{0.0f};
    float maxSample{0.0f};
    bool hasSamples{false};
};

// Downsamples `samples` into `pixelWidth` columns, each holding the min/max
// sample value across the frames that map to it — "see the gross shape,
// not precise values" (tests are what verify precise values elsewhere).
// Pure, no ImGui/AudioSampleBuffer dependency, so it stays testable without
// a display — same principle as piano_roll_grid.hpp (Fase 14). Ported from
// tools/gui_debug/main.cpp's drawWaveformLine() (Fase 9), which called this
// same downsampling inline.
//
// Returns an empty vector if `pixelWidth <= 0`; returns `pixelWidth`
// columns with `hasSamples == false` if `samples` is empty.
[[nodiscard]] std::vector<WaveformColumn> computeWaveformColumns(std::span<const float> samples, int pixelWidth);

}  // namespace daw::gui::waveform_editor
