#pragma once

#include <cstdint>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::core::tempo {

// One metronome click, offset in samples from the start of the requested
// window. `isAccent` is true on the first beat of a bar (per
// TimeSignatureMap), matching the traditional louder/higher-pitched
// downbeat click.
struct MetronomeClickEvent {
    std::uint32_t sampleOffset{0};
    bool isAccent{false};
};

// Computes every beat-boundary click falling within [startSeconds,
// endSeconds), given `tempoMap`/`timeSigMap`. Pure domain composition, like
// computeElasticLoopStretchRatio (Fase 6): no audio graph integration here,
// since there is no Transport/playhead yet (Fase 8) to supply a real block
// window. Returns an empty list if the window is empty or degenerate.
[[nodiscard]] std::vector<MetronomeClickEvent> scheduleMetronomeClicks(const TempoMap& tempoMap,
                                                                        const TimeSignatureMap& timeSigMap,
                                                                        double sampleRate, double startSeconds,
                                                                        double endSeconds);

}  // namespace daw::core::tempo
