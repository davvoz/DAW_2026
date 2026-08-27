#pragma once

#include <cstdint>
#include <string>

namespace daw::gui::pianoroll {

// Fixed grid parameters for the minimal piano roll (Fase 14, scope ridotto —
// see ARCHITECTURE.md): no zoom/scroll this phase, so the whole grid always
// maps onto whatever canvas size ImGui gives it.
struct PianoRollGridSettings {
    double gridResolutionBeats{0.25};  // 1/16 note
    double visibleBeats{8.0};          // 2 bars of 4/4
    std::uint8_t lowestPitch{48};      // C3
    std::uint8_t highestPitch{83};     // B5 (3 octaves)
};

// Pure pixel<->domain coordinate math, deliberately free of any ImGui
// dependency so it stays unit-testable without a display — same principle
// as dsp/clip/warp_render_plan.hpp (Fase 9): planning/math separated from
// execution. PianoRollView (ImGui-coupled) calls only these, never inline
// coordinate arithmetic.

[[nodiscard]] float beatToX(double beat, float canvasX, float canvasWidth,
                             const PianoRollGridSettings& settings) noexcept;
[[nodiscard]] double xToBeat(float x, float canvasX, float canvasWidth,
                              const PianoRollGridSettings& settings) noexcept;

// Returns the top-of-row y coordinate for `pitch` (higher pitch -> smaller
// y, piano-keyboard convention). Row height is canvasHeight / number of
// visible pitches.
[[nodiscard]] float pitchToY(std::uint8_t pitch, float canvasY, float canvasHeight,
                              const PianoRollGridSettings& settings) noexcept;
// Inverse of pitchToY; clamps to [lowestPitch, highestPitch].
[[nodiscard]] std::uint8_t yToPitch(float y, float canvasY, float canvasHeight,
                                     const PianoRollGridSettings& settings) noexcept;

// Nearest-grid-line snap. Thin wrapper over WarpMarkerTrack::snapToGrid()
// (Fase 4), reused here rather than duplicated — third use of that same
// primitive after core/midi/midi_quantizer.cpp (Fase 12).
[[nodiscard]] double snapBeatToGrid(double beat, double gridResolutionBeats) noexcept;

// Scientific pitch notation (MIDI 60 = C4), for row labels only.
[[nodiscard]] std::string midiNoteName(std::uint8_t pitch);

}  // namespace daw::gui::pianoroll
