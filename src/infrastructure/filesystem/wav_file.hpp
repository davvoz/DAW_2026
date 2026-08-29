#pragma once

#include <string>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::infrastructure::filesystem {

[[nodiscard]] bool loadWavFile(const std::string& path, daw::core::clip::AudioSampleBuffer& outBuffer,
                                std::string& error);

}
