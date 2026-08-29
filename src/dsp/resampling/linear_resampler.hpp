#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::dsp::resampling {

[[nodiscard]] std::shared_ptr<const daw::core::clip::AudioSampleBuffer> resampleToSampleRate(
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> input, double targetSampleRate);

}
