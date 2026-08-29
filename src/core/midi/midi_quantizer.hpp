#pragma once

#include <vector>

#include "core/midi/midi_event.hpp"

namespace daw::core::midi {

struct QuantizeSettings {
    double gridResolutionBeats{0.25};
    float strengthPercent{100.0f};
    bool quantizeNoteEnds{false};
};

void quantizeNotes(std::vector<MidiNoteEvent>& notes, const QuantizeSettings& settings);

}
