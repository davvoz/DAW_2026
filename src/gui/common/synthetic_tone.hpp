#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::gui::common {

[[nodiscard]] std::shared_ptr<daw::core::clip::AudioSampleBuffer> makeSineToneBuffer(float frequencyHz,
                                                                                       float durationSeconds,
                                                                                       double sampleRate);

}
