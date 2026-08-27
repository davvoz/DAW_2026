#pragma once

#include <cstdint>

namespace daw::core::midi {

// A single MIDI note, clip-local. `startBeat`/`durationBeats` use the
// project-wide "1.0 beat = one quarter note" convention already established
// by TempoMap/TimeSignatureMap (Fase 7). Trust domain data, same convention
// as AudioClip (Fase 9): callers are responsible for keeping a clip's
// `notes` vector sorted by startBeat, not enforced here.
struct MidiNoteEvent {
    std::uint8_t pitch{60};      // MIDI note number, 0-127 (60 = middle C)
    std::uint8_t velocity{100};  // 0-127
    std::uint8_t channel{0};     // 0-15
    double startBeat{0.0};
    double durationBeats{1.0};
};

// A single MIDI control-change event, clip-local. CC is a step function in
// real MIDI (holds its value until the next event on the same
// controller/channel, never interpolated) — see midi_clip.hpp's
// ccValueAtBeat().
struct MidiCcEvent {
    std::uint8_t controller{0};  // 0-127 (7 = channel volume, 1 = mod wheel, ...)
    std::uint8_t value{0};       // 0-127
    std::uint8_t channel{0};     // 0-15
    double beat{0.0};
};

}  // namespace daw::core::midi
