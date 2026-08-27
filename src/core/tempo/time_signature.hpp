#pragma once

#include <cstdint>

namespace daw::core::tempo {

// Number of ticks per beat (1 beat = one quarter note). 960 is a common,
// finely-divisible PPQ-style resolution; shared here so the future MIDI
// Piano Roll (Fase 12) reuses the same subdivision instead of defining its
// own.
inline constexpr std::uint32_t kTicksPerBeat = 960;

// One time signature change, starting at `barIndex` (0-based) and holding
// until the next change (or the end of the project). `numerator` beats of
// `denominator`-note duration per bar, e.g. {4, 4} = 4/4, {3, 4} = 3/4,
// {6, 8} = 6/8.
struct TimeSignaturePoint {
    std::int64_t barIndex{0};
    std::uint32_t numerator{4};
    std::uint32_t denominator{4};

    // Beats (quarter notes) per bar under this signature, e.g. 6/8 = 3.0.
    [[nodiscard]] double beatsPerBar() const noexcept {
        return static_cast<double>(numerator) * (4.0 / static_cast<double>(denominator));
    }
};

// A musical position expressed as bar/beat/tick rather than a raw beat
// count. `bar` and `beatInBar` are 0-based (bar 0, beat 0 is the project's
// first beat); display-layer +1 offsets are the GUI's responsibility
// (Fase 14). `tick` is in [0, kTicksPerBeat).
struct MusicalPosition {
    std::int64_t bar{0};
    std::uint32_t beatInBar{0};
    std::uint32_t tick{0};
};

}  // namespace daw::core::tempo
