#pragma once

#include <cstddef>
#include <optional>

#include "core/midi/midi_clip.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "gui/pianoroll/piano_roll_grid.hpp"

namespace daw::gui::pianoroll {

class PianoRollView {
public:
    explicit PianoRollView(PianoRollGridSettings settings = {});

    // playheadSongBeats is the transport position in song beats; pass std::nullopt when there's no
    // loaded engine to track. Mirrors WaveformView::drawEditable's playheadSongBeats parameter.
    void draw(daw::core::midi::MidiClip& clip, const daw::core::tempo::TimeSignatureMap& timeSignatureMap,
              std::optional<double> playheadSongBeats = std::nullopt);

    [[nodiscard]] const PianoRollGridSettings& settings() const noexcept { return settings_; }

    [[nodiscard]] std::optional<std::size_t> selectedNoteIndex() const noexcept { return selectedIndex_; }

private:
    PianoRollGridSettings settings_;
    std::optional<std::size_t> selectedIndex_;
};

}
