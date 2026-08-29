#pragma once

#include <cstdint>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::core::tempo {

struct MetronomeClickEvent {
    std::uint32_t sampleOffset{0};
    bool isAccent{false};
};

[[nodiscard]] std::vector<MetronomeClickEvent> scheduleMetronomeClicks(const TempoMap& tempoMap,
                                                                        const TimeSignatureMap& timeSigMap,
                                                                        double sampleRate, double startSeconds,
                                                                        double endSeconds);

}
