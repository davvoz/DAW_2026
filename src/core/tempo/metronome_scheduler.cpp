#include "core/tempo/metronome_scheduler.hpp"

#include <algorithm>
#include <cmath>

#include "core/looping/quantize.hpp"

namespace daw::core::tempo {

std::vector<MetronomeClickEvent> scheduleMetronomeClicks(const TempoMap& tempoMap,
                                                           const TimeSignatureMap& timeSigMap, double sampleRate,
                                                           double startSeconds, double endSeconds) {
    std::vector<MetronomeClickEvent> events;
    if (sampleRate <= 0.0 || endSeconds <= startSeconds) {
        return events;
    }

    const double startBeat = tempoMap.secondsToBeat(startSeconds);
    double clickBeat = daw::core::looping::nextQuantizedBeat(startBeat, 1.0);

    while (true) {
        const double clickSeconds = tempoMap.beatToSeconds(clickBeat);
        if (clickSeconds >= endSeconds) {
            break;
        }

        // Clamp against floating-point round-trip error at the window's own
        // start boundary (beatToSeconds(secondsToBeat(startSeconds)) can
        // land a fraction of a sample before startSeconds).
        const double rawSamples = std::max(0.0, (clickSeconds - startSeconds) * sampleRate);
        const auto sampleOffset = static_cast<std::uint32_t>(std::llround(rawSamples));

        const MusicalPosition position = timeSigMap.beatToMusicalPosition(clickBeat);
        events.push_back(MetronomeClickEvent{sampleOffset, position.beatInBar == 0});

        clickBeat += 1.0;
    }

    return events;
}

}  // namespace daw::core::tempo
