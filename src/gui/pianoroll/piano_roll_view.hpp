#pragma once

#include <cstddef>
#include <optional>

#include "core/midi/midi_clip.hpp"
#include "gui/pianoroll/piano_roll_grid.hpp"

namespace daw::gui::pianoroll {

class PianoRollView {
public:
    explicit PianoRollView(PianoRollGridSettings settings = {});

    void draw(daw::core::midi::MidiClip& clip);

    [[nodiscard]] const PianoRollGridSettings& settings() const noexcept { return settings_; }

    [[nodiscard]] std::optional<std::size_t> selectedNoteIndex() const noexcept { return selectedIndex_; }

private:
    PianoRollGridSettings settings_;
    std::optional<std::size_t> selectedIndex_;
};

}
