#pragma once

#include "core/looping/loop_region.hpp"

namespace daw::core::looping {

// Wraps an ever-increasing raw playhead position into a LoopRegion.
// Realtime-safe: no allocation, no lock, O(1) — ready for a future
// ClipPlayer graph node (Fase 9+) to call from the audio thread without
// further design work, unlike WarpMarkerTrack (Fase 4), which is
// deliberately not realtime-safe (std::vector-backed marker search).
class LoopCursor {
public:
    explicit LoopCursor(LoopRegion region) noexcept : region_(region) {}

    // Setup-thread-only by convention (same single-writer assumption as
    // GraphEngine's setup methods, Fase 3): assigning a two-double struct
    // isn't atomic, so this must not run concurrently with wrap() from
    // another thread.
    void setRegion(LoopRegion region) noexcept { region_ = region; }

    [[nodiscard]] const LoopRegion& region() const noexcept { return region_; }

    // Positions before region().startPosition pass through unchanged —
    // they represent lead-in content before looping begins, not something
    // to wrap. A degenerate (zero/negative-length) region always returns
    // startPosition rather than dividing by zero.
    [[nodiscard]] double wrap(double rawPosition) const noexcept;

private:
    LoopRegion region_;
};

}  // namespace daw::core::looping
