#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/midi/midi_event.hpp"

namespace daw::gui::inspector {

class NoteInspectorView {
public:

    void draw(std::vector<daw::core::midi::MidiNoteEvent>& notes, std::optional<std::size_t> selectedIndex);
};

}
