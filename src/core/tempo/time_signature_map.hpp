#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/tempo/time_signature.hpp"

namespace daw::core::tempo {

class TimeSignatureMap {
public:

    TimeSignatureMap();

    std::size_t insertPoint(TimeSignaturePoint point);

    void removePoint(std::size_t index);

    void movePoint(std::size_t index, TimeSignaturePoint newPosition);

    [[nodiscard]] std::size_t numPoints() const noexcept { return points_.size(); }
    [[nodiscard]] const TimeSignaturePoint& point(std::size_t index) const { return points_[index]; }

    [[nodiscard]] MusicalPosition beatToMusicalPosition(double beatPosition) const;
    [[nodiscard]] double musicalPositionToBeat(const MusicalPosition& position) const;

    [[nodiscard]] TimeSignaturePoint signatureAtBeat(double beatPosition) const;

private:
    void sortPoints();

    std::vector<TimeSignaturePoint> points_;
};

}
