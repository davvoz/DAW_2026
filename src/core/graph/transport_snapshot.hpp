#pragma once

#include <cstdint>

namespace daw::core::graph {

struct TransportSnapshot {
    std::int64_t positionSamples{0};
    double positionSeconds{0.0};
    double positionQuarterNotes{0.0};
    bool musicalPositionValid{false};

    double tempoBpm{120.0};
    bool tempoValid{false};

    std::uint32_t timeSigNumerator{4};
    std::uint32_t timeSigDenominator{4};
    bool timeSigValid{false};

    bool isPlaying{false};
    bool isLooping{false};
    bool isRecording{false};
    double loopStartQuarterNotes{0.0};
    double loopEndQuarterNotes{0.0};
};

}
