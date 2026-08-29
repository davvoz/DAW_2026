#pragma once

#include <cstdint>
#include <string>

namespace daw::gui::pianoroll {

struct PianoRollGridSettings {
    double gridResolutionBeats{0.25};
    double visibleBeats{8.0};
    std::uint8_t lowestPitch{48};
    std::uint8_t highestPitch{83};
};

[[nodiscard]] float beatToX(double beat, float canvasX, float canvasWidth,
                             const PianoRollGridSettings& settings) noexcept;
[[nodiscard]] double xToBeat(float x, float canvasX, float canvasWidth,
                              const PianoRollGridSettings& settings) noexcept;

[[nodiscard]] float pitchToY(std::uint8_t pitch, float canvasY, float canvasHeight,
                              const PianoRollGridSettings& settings) noexcept;

[[nodiscard]] std::uint8_t yToPitch(float y, float canvasY, float canvasHeight,
                                     const PianoRollGridSettings& settings) noexcept;

[[nodiscard]] double snapBeatToGrid(double beat, double gridResolutionBeats) noexcept;

[[nodiscard]] std::string midiNoteName(std::uint8_t pitch);

}
