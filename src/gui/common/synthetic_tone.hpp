#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::gui::common {

// A stereo sine tone buffer, used everywhere a tab needs a quick source
// without loading a WAV file (Clip Editor, Arrangement view). Factored out
// once a second call site needed the exact same ~10 lines.
[[nodiscard]] std::shared_ptr<daw::core::clip::AudioSampleBuffer> makeSineToneBuffer(float frequencyHz,
                                                                                       float durationSeconds,
                                                                                       double sampleRate);

}  // namespace daw::gui::common
