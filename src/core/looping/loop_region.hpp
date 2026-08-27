#pragma once

namespace daw::core::looping {

// Whether a LoopRegion's positions are measured in beats (locked to the
// project's tempo — Tempo Map, Fase 7) or in seconds (independent of
// tempo). Neither this type nor LoopCursor/quantize.hpp perform any
// beat<->second conversion themselves: that is Tempo Map's job. Positions
// here are opaque numbers whose unit is determined entirely by `mode`.
enum class LoopSyncMode {
    BeatSync,
    FreeSync,
};

struct LoopRegion {
    double startPosition{0.0};
    double endPosition{1.0};
    LoopSyncMode mode{LoopSyncMode::BeatSync};

    [[nodiscard]] double length() const noexcept { return endPosition - startPosition; }
    [[nodiscard]] bool isValid() const noexcept { return endPosition > startPosition; }
};

}  // namespace daw::core::looping
