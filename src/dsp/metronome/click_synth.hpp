#pragma once

#include <span>

namespace daw::dsp::metronome {

void synthesizeClick(std::span<float> output, double sampleRate, bool accent) noexcept;

}
