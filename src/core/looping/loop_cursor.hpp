#pragma once

#include "core/looping/loop_region.hpp"

namespace daw::core::looping {

class LoopCursor {
public:
    explicit LoopCursor(LoopRegion region) noexcept : region_(region) {}

    void setRegion(LoopRegion region) noexcept { region_ = region; }

    [[nodiscard]] const LoopRegion& region() const noexcept { return region_; }

    [[nodiscard]] double wrap(double rawPosition) const noexcept;

private:
    LoopRegion region_;
};

}
