#pragma once

#include <vector>

#include "core/midi/midi_event.hpp"

namespace daw::core::midi {

struct GrooveStep {
    double timingOffsetBeats{0.0};
    float velocityScale{1.0f};  // multiplies velocity, result clamped to [0, 127]
};

// A cyclic groove: `steps` repeats every `steps.size() * stepGridBeats`
// beats. Template application, not extraction (see ARCHITECTURE.md Fase 12,
// decisione 3): building a groove from a reference clip's real timing
// deviations is a separate algorithm, deliberately out of scope this phase.
struct GrooveTemplate {
    double stepGridBeats{0.25};
    std::vector<GrooveStep> steps;

    // Classic binary swing: even steps (index 0, 2, ...) stay on-grid, odd
    // steps are delayed. swingPercent == 50 is straight (no delay);
    // swingPercent == 66.667 is the traditional triplet swing feel.
    [[nodiscard]] static GrooveTemplate makeSwing(double stepGridBeats, float swingPercent);
};

// Applies `groove` to `notes` cyclically, aligned so that `patternStartBeat`
// is the start of step 0. No-op if `groove.steps` is empty or
// `groove.stepGridBeats <= 0`.
void applyGroove(std::vector<MidiNoteEvent>& notes, const GrooveTemplate& groove, double patternStartBeat = 0.0);

}  // namespace daw::core::midi
