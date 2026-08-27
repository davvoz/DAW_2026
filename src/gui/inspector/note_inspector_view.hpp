#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/midi/midi_event.hpp"

namespace daw::gui::inspector {

// Numeric details/editing for the currently selected piano-roll note (Fase
// 14, quarta parte) — the precision complement to PianoRollView's
// deliberately visual-only editing (drag/click, no numeric fields; see
// ARCHITECTURE.md Fase 14, decisione 4). Scoped to the piano roll's note
// selection only, not mixer channels or warp markers (see decisione 1 of
// this part).
class NoteInspectorView {
public:
    // Shows a placeholder if `selectedIndex` is nullopt or out of range
    // for `notes`; otherwise shows/edits notes[*selectedIndex]'s pitch
    // (with its note name), velocity, startBeat, durationBeats, writing
    // changes back directly. Call between ImGui::NewFrame() and
    // ImGui::Render(), inside an active ImGui window.
    void draw(std::vector<daw::core::midi::MidiNoteEvent>& notes, std::optional<std::size_t> selectedIndex);
};

}  // namespace daw::gui::inspector
