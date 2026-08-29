#pragma once

#include <span>

namespace daw::dsp::looping {

void applyEqualPowerCrossfade(std::span<const float> tail, std::span<const float> head, std::span<float> output);

}
