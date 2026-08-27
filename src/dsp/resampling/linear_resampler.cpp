#include "dsp/resampling/linear_resampler.hpp"

#include <cmath>

namespace daw::dsp::resampling {

using daw::core::clip::AudioSampleBuffer;

std::shared_ptr<const AudioSampleBuffer> resampleToSampleRate(std::shared_ptr<const AudioSampleBuffer> input,
                                                                double targetSampleRate) {
    if (!input || input->sampleRate <= 0.0 || targetSampleRate <= 0.0 || input->sampleRate == targetSampleRate) {
        return input;
    }

    const std::size_t sourceFrames = input->numFrames();
    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = targetSampleRate;
    result->channels.resize(input->numChannels());
    if (sourceFrames == 0) {
        return result;
    }

    // Output frame count from real-world duration, not a naive
    // frameCount * ratio: rounding the duration directly (rather than
    // rounding each per-frame source position independently) is what keeps
    // a render's total length matching what the caller actually asked for
    // in seconds, the same duration-first convention already used by
    // renderWarped's own outputTotalFrames (clip_renderer.cpp).
    const double durationSeconds = static_cast<double>(sourceFrames) / input->sampleRate;
    const auto outputFrames = static_cast<std::size_t>(std::llround(durationSeconds * targetSampleRate));
    const double sourceFramesPerOutputFrame = input->sampleRate / targetSampleRate;

    for (std::size_t c = 0; c < input->numChannels(); ++c) {
        const auto& inChannel = input->channels[c];
        auto& outChannel = result->channels[c];
        outChannel.resize(outputFrames);
        for (std::size_t i = 0; i < outputFrames; ++i) {
            const double sourcePos = static_cast<double>(i) * sourceFramesPerOutputFrame;
            const auto index0 = static_cast<std::size_t>(sourcePos);
            const double frac = sourcePos - static_cast<double>(index0);
            const float sample0 = index0 < sourceFrames ? inChannel[index0] : 0.0f;
            const std::size_t index1 = index0 + 1;
            const float sample1 = index1 < sourceFrames ? inChannel[index1] : 0.0f;
            outChannel[i] = static_cast<float>(sample0 + (sample1 - sample0) * frac);
        }
    }
    return result;
}

}  // namespace daw::dsp::resampling
