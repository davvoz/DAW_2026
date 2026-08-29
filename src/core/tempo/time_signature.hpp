#pragma once

#include <cstdint>

namespace daw::core::tempo {

inline constexpr std::uint32_t kTicksPerBeat = 960;

struct TimeSignaturePoint {
    std::int64_t barIndex{0};
    std::uint32_t numerator{4};
    std::uint32_t denominator{4};

    [[nodiscard]] double beatsPerBar() const noexcept {
        return static_cast<double>(numerator) * (4.0 / static_cast<double>(denominator));
    }
};

struct MusicalPosition {
    std::int64_t bar{0};
    std::uint32_t beatInBar{0};
    std::uint32_t tick{0};
};

}
