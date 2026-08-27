#include "gui/pianoroll/piano_roll_grid.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/warping/warp_marker_track.hpp"

namespace daw::gui::pianoroll {

namespace {
constexpr std::array<const char*, 12> kNoteNames = {"C",  "C#", "D",  "D#", "E",  "F",
                                                       "F#", "G",  "G#", "A",  "A#", "B"};
}  // namespace

float beatToX(double beat, float canvasX, float canvasWidth, const PianoRollGridSettings& settings) noexcept {
    if (settings.visibleBeats <= 0.0) {
        return canvasX;
    }
    return canvasX + static_cast<float>(beat / settings.visibleBeats) * canvasWidth;
}

double xToBeat(float x, float canvasX, float canvasWidth, const PianoRollGridSettings& settings) noexcept {
    if (canvasWidth <= 0.0f) {
        return 0.0;
    }
    return static_cast<double>((x - canvasX) / canvasWidth) * settings.visibleBeats;
}

namespace {
int numVisiblePitches(const PianoRollGridSettings& settings) noexcept {
    return static_cast<int>(settings.highestPitch) - static_cast<int>(settings.lowestPitch) + 1;
}
}  // namespace

float pitchToY(std::uint8_t pitch, float canvasY, float canvasHeight, const PianoRollGridSettings& settings) noexcept {
    const int numRows = numVisiblePitches(settings);
    if (numRows <= 0) {
        return canvasY;
    }
    const float rowHeight = canvasHeight / static_cast<float>(numRows);
    const int rowFromTop = static_cast<int>(settings.highestPitch) - static_cast<int>(pitch);
    return canvasY + static_cast<float>(rowFromTop) * rowHeight;
}

std::uint8_t yToPitch(float y, float canvasY, float canvasHeight, const PianoRollGridSettings& settings) noexcept {
    const int numRows = numVisiblePitches(settings);
    if (numRows <= 0 || canvasHeight <= 0.0f) {
        return settings.lowestPitch;
    }
    const float rowHeight = canvasHeight / static_cast<float>(numRows);
    const int rowFromTop = static_cast<int>((y - canvasY) / rowHeight);
    const int clampedRow = std::clamp(rowFromTop, 0, numRows - 1);
    return static_cast<std::uint8_t>(static_cast<int>(settings.highestPitch) - clampedRow);
}

double snapBeatToGrid(double beat, double gridResolutionBeats) noexcept {
    return daw::core::warping::WarpMarkerTrack::snapToGrid(beat, gridResolutionBeats);
}

std::string midiNoteName(std::uint8_t pitch) {
    const int octave = pitch / 12 - 1;
    const char* name = kNoteNames[pitch % 12];
    return std::string(name) + std::to_string(octave);
}

}  // namespace daw::gui::pianoroll
