#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/looping/loop_region.hpp"
#include "core/midi/midi_event.hpp"

namespace daw::core::midi {

struct MidiClip {
    std::string name;
    double startPositionBeats{0.0};

    std::vector<MidiNoteEvent> notes;
    std::vector<MidiCcEvent> ccEvents;

    std::optional<double> lengthBeats{};

    bool loopEnabled{false};
    daw::core::looping::LoopRegion loopRegion{};
};

[[nodiscard]] inline std::optional<std::uint8_t> ccValueAtBeat(std::span<const MidiCcEvent> events,
                                                                  std::uint8_t controller, std::uint8_t channel,
                                                                  double beat) noexcept {
    std::optional<std::uint8_t> result;
    double resultBeat = 0.0;
    for (const auto& event : events) {
        if (event.controller != controller || event.channel != channel || event.beat > beat) {
            continue;
        }
        if (!result.has_value() || event.beat >= resultBeat) {
            result = event.value;
            resultBeat = event.beat;
        }
    }
    return result;
}

}
