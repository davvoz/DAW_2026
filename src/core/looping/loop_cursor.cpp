#include "core/looping/loop_cursor.hpp"

#include <cmath>

namespace daw::core::looping {

double LoopCursor::wrap(double rawPosition) const noexcept {
    const double length = region_.length();
    if (length <= 0.0) {
        return region_.startPosition;
    }
    if (rawPosition < region_.startPosition) {
        return rawPosition;
    }
    const double offset = std::fmod(rawPosition - region_.startPosition, length);
    return region_.startPosition + offset;
}

}  // namespace daw::core::looping
