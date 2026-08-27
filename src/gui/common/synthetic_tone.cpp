#include "gui/common/synthetic_tone.hpp"

#include <cmath>
#include <numbers>

namespace daw::gui::common {

using daw::core::clip::AudioSampleBuffer;

std::shared_ptr<AudioSampleBuffer> makeSineToneBuffer(float frequencyHz, float durationSeconds, double sampleRate) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = sampleRate;
    const auto numFrames = static_cast<std::size_t>(static_cast<double>(durationSeconds) * sampleRate);
    buffer->channels.assign(2, std::vector<float>(numFrames));
    for (std::size_t i = 0; i < numFrames; ++i) {
        const double sample =
            std::sin(2.0 * std::numbers::pi * static_cast<double>(frequencyHz) * static_cast<double>(i) / sampleRate);
        buffer->channels[0][i] = static_cast<float>(sample);
        buffer->channels[1][i] = static_cast<float>(sample);
    }
    return buffer;
}

}  // namespace daw::gui::common
