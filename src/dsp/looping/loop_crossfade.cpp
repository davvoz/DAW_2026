#include "dsp/looping/loop_crossfade.hpp"

#include <cmath>
#include <numbers>

namespace daw::dsp::looping {

void applyEqualPowerCrossfade(std::span<const float> tail, std::span<const float> head, std::span<float> output) {
    const std::size_t n = output.size();
    if (n == 0) {
        return;
    }
    const double denominator = n > 1 ? static_cast<double>(n - 1) : 1.0;

    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / denominator;
        const double angle = t * std::numbers::pi / 2.0;
        const auto fadeOutGain = static_cast<float>(std::cos(angle));
        const auto fadeInGain = static_cast<float>(std::sin(angle));
        output[i] = tail[i] * fadeOutGain + head[i] * fadeInGain;
    }
}

}  // namespace daw::dsp::looping
