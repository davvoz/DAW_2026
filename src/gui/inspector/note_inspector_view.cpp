#include "gui/inspector/note_inspector_view.hpp"

#include <algorithm>

#include <imgui.h>

#include "gui/pianoroll/piano_roll_grid.hpp"

namespace daw::gui::inspector {

using daw::core::midi::MidiNoteEvent;

void NoteInspectorView::draw(std::vector<MidiNoteEvent>& notes, std::optional<std::size_t> selectedIndex) {
    if (!selectedIndex.has_value() || *selectedIndex >= notes.size()) {
        ImGui::TextWrapped("Nessuna nota selezionata. Clicca una nota nel piano roll.");
        return;
    }

    MidiNoteEvent& note = notes[*selectedIndex];

    ImGui::Text("Nota: %s", daw::gui::pianoroll::midiNoteName(note.pitch).c_str());

    int pitch = note.pitch;
    if (ImGui::DragInt("Pitch (MIDI)", &pitch, 1.0f, 0, 127)) {
        note.pitch = static_cast<std::uint8_t>(std::clamp(pitch, 0, 127));
    }

    int velocity = note.velocity;
    if (ImGui::DragInt("Velocity", &velocity, 1.0f, 0, 127)) {
        note.velocity = static_cast<std::uint8_t>(std::clamp(velocity, 0, 127));
    }

    auto startBeat = static_cast<float>(note.startBeat);
    if (ImGui::DragFloat("Start (beat)", &startBeat, 0.01f, 0.0f, 1000.0f, "%.2f")) {
        note.startBeat = std::max(static_cast<double>(startBeat), 0.0);
    }

    auto durationBeats = static_cast<float>(note.durationBeats);
    if (ImGui::DragFloat("Duration (beat)", &durationBeats, 0.01f, 0.01f, 1000.0f, "%.2f")) {
        note.durationBeats = std::max(static_cast<double>(durationBeats), 0.01);
    }
}

}  // namespace daw::gui::inspector
