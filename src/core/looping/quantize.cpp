#include "core/looping/quantize.hpp"

#include <cmath>

namespace daw::core::looping {

double nextQuantizedBeat(double beatPosition, double gridResolutionBeats) noexcept {
    if (gridResolutionBeats <= 0.0) {
        return beatPosition;
    }
    return std::ceil(beatPosition / gridResolutionBeats) * gridResolutionBeats;
}

}  // namespace daw::core::looping
