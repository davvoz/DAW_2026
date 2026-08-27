#include "core/midi/groove_template.hpp"

#include <algorithm>
#include <cmath>

namespace daw::core::midi {

GrooveTemplate GrooveTemplate::makeSwing(double stepGridBeats, float swingPercent) {
    GrooveStep onBeat;
    onBeat.timingOffsetBeats = 0.0;
    onBeat.velocityScale = 1.0f;

    GrooveStep offBeat;
    offBeat.timingOffsetBeats = (static_cast<double>(swingPercent) / 100.0 - 0.5) * 2.0 * stepGridBeats;
    offBeat.velocityScale = 1.0f;

    return GrooveTemplate{stepGridBeats, {onBeat, offBeat}};
}

void applyGroove(std::vector<MidiNoteEvent>& notes, const GrooveTemplate& groove, double patternStartBeat) {
    if (groove.steps.empty() || groove.stepGridBeats <= 0.0) {
        return;
    }
    const auto numSteps = static_cast<std::ptrdiff_t>(groove.steps.size());
    for (auto& note : notes) {
        const double relative = note.startBeat - patternStartBeat;
        std::ptrdiff_t stepIndex = 0;
        if (relative >= 0.0) {
            const auto rawIndex = static_cast<std::ptrdiff_t>(std::floor(relative / groove.stepGridBeats));
            stepIndex = rawIndex % numSteps;
        }
        const GrooveStep& step = groove.steps[static_cast<std::size_t>(stepIndex)];
        note.startBeat += step.timingOffsetBeats;

        const float scaledVelocity = static_cast<float>(note.velocity) * step.velocityScale;
        note.velocity = static_cast<std::uint8_t>(std::clamp(std::lround(scaledVelocity), 0L, 127L));
    }
}

}  // namespace daw::core::midi
