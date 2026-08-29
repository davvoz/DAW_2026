#pragma once

#include <cstddef>
#include <vector>

#include "core/tempo/tempo_point.hpp"

namespace daw::core::tempo {

class TempoMap {
public:

    TempoMap();

    std::size_t insertPoint(TempoPoint point);

    void removePoint(std::size_t index);

    void movePoint(std::size_t index, TempoPoint newPosition);

    [[nodiscard]] std::size_t numPoints() const noexcept { return points_.size(); }
    [[nodiscard]] const TempoPoint& point(std::size_t index) const { return points_[index]; }

    [[nodiscard]] double beatToSeconds(double beatPosition) const;
    [[nodiscard]] double secondsToBeat(double seconds) const;

    [[nodiscard]] double bpmAtBeat(double beatPosition) const;

private:
    void sortPoints();

    std::vector<TempoPoint> points_;
};

}
