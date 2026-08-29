#pragma once

namespace daw::core::looping {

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

}
