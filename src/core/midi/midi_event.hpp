#pragma once

#include <cstdint>

namespace daw::core::midi {

struct MidiNoteEvent {
    std::uint8_t pitch{60};
    std::uint8_t velocity{100};
    std::uint8_t channel{0};
    double startBeat{0.0};
    double durationBeats{1.0};
};

struct MidiCcEvent {
    std::uint8_t controller{0};
    std::uint8_t value{0};
    std::uint8_t channel{0};
    double beat{0.0};
};

}
