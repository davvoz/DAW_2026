#pragma once

#include <cstddef>
#include <optional>

#include "core/midi/midi_clip.hpp"
#include "gui/pianoroll/piano_roll_grid.hpp"

namespace daw::gui::pianoroll {

// Renders and edits a MidiClip's notes on an ImGui canvas: click an empty
// cell to add a note (fixed velocity/duration — see ARCHITECTURE.md Fase
// 14, decisione 4), drag a note's body to move it, drag its right edge to
// resize duration, right-click to delete. Fixed grid, no zoom/scroll this
// phase. All coordinate math goes through piano_roll_grid.hpp, never
// inline — this class is pure ImGui glue.
//
// Deliberately does NOT keep clip.notes sorted by startBeat during editing:
// notes are addressed by vector index for the duration of a drag (ImGui's
// per-frame ID stack), and re-sorting mid-drag would silently reassign
// which note the drag is attached to. Sorting (required by
// MidiClipPlayerNode) happens once, at playback time, in
// PianoRollAudioController::play().
class PianoRollView {
public:
    explicit PianoRollView(PianoRollGridSettings settings = {});

    // Draws the canvas and applies any edits directly to clip.notes. Call
    // between ImGui::NewFrame() and ImGui::Render(), inside an active ImGui
    // window.
    void draw(daw::core::midi::MidiClip& clip);

    [[nodiscard]] const PianoRollGridSettings& settings() const noexcept { return settings_; }

    // The note currently selected (Fase 14, quarta parte — the Inspector
    // reads this), or nullopt. A plain click (not drag) on a note's body
    // selects it; adding a note selects it; deleting the selected note
    // clears the selection.
    [[nodiscard]] std::optional<std::size_t> selectedNoteIndex() const noexcept { return selectedIndex_; }

private:
    PianoRollGridSettings settings_;
    std::optional<std::size_t> selectedIndex_;
};

}  // namespace daw::gui::pianoroll
