#pragma once

#include <vector>

#include "core/midi/midi_event.hpp"

namespace daw::core::midi {

struct GrooveStep {
    double timingOffsetBeats{0.0};
    float velocityScale{1.0f};
};

struct GrooveTemplate {
    double stepGridBeats{0.25};
    std::vector<GrooveStep> steps;

    [[nodiscard]] static GrooveTemplate makeSwing(double stepGridBeats, float swingPercent);
};

void applyGroove(std::vector<MidiNoteEvent>& notes, const GrooveTemplate& groove, double patternStartBeat = 0.0);

}
