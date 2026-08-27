#include "dsp/resampling/linear_resampler.hpp"

#include <cmath>
#include <complex>
#include <numbers>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "dsp/spectral/fft.hpp"

namespace daw::dsp::resampling {
namespace {

using daw::core::clip::AudioSampleBuffer;

std::shared_ptr<AudioSampleBuffer> makeSineBuffer(double sampleRate, double frequencyHz, double durationSeconds) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = sampleRate;
    const auto numSamples = static_cast<std::size_t>(durationSeconds * sampleRate);
    std::vector<float> channel(numSamples);
    for (std::size_t i = 0; i < numSamples; ++i) {
        channel[i] =
            static_cast<float>(std::sin(2.0 * std::numbers::pi * frequencyHz * static_cast<double>(i) / sampleRate));
    }
    buffer->channels.push_back(std::move(channel));
    return buffer;
}

// Largest power of two <= value (forwardFft requires an exact power of two;
// see dsp/spectral/fft.hpp) — same helper already duplicated between
// signalsmith_time_stretch_test.cpp and clip_renderer_test.cpp; kept local
// here too rather than extracted, same "a few similar lines beats a
// speculative shared helper" convention already used for both.
std::size_t largestPowerOfTwoAtMost(std::size_t value) {
    std::size_t p = 1;
    while (p * 2 <= value) {
        p *= 2;
    }
    return p;
}

double dominantFrequency(std::span<const float> signal, double sampleRate) {
    const std::size_t windowSize = largestPowerOfTwoAtMost(signal.size());
    std::vector<std::complex<float>> buffer(windowSize);
    for (std::size_t i = 0; i < windowSize; ++i) {
        const double w =
            0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(windowSize - 1));
        buffer[i] = std::complex<float>(signal[i] * static_cast<float>(w), 0.0f);
    }
    daw::dsp::spectral::forwardFft(buffer);

    std::size_t peakBin = 0;
    float peakMagnitude = 0.0f;
    for (std::size_t bin = 1; bin < windowSize / 2; ++bin) {
        const float magnitude = std::abs(buffer[bin]);
        if (magnitude > peakMagnitude) {
            peakMagnitude = magnitude;
            peakBin = bin;
        }
    }
    return static_cast<double>(peakBin) * sampleRate / static_cast<double>(windowSize);
}

TEST(LinearResamplerTest, NoOpWhenRatesAlreadyMatchReturnsSameBufferIdentity) {
    auto source = makeSineBuffer(44100.0, 440.0, 0.5);
    const auto result = resampleToSampleRate(source, 44100.0);
    EXPECT_EQ(result, source);
}

TEST(LinearResamplerTest, NullInputIsPassedThroughUnchanged) {
    const std::shared_ptr<const AudioSampleBuffer> null;
    EXPECT_EQ(resampleToSampleRate(null, 44100.0), null);
}

TEST(LinearResamplerTest, UpsamplingPreservesDurationInSeconds) {
    auto source = makeSineBuffer(44100.0, 440.0, 1.0);
    const auto result = resampleToSampleRate(source, 48000.0);

    EXPECT_DOUBLE_EQ(result->sampleRate, 48000.0);
    EXPECT_NEAR(static_cast<double>(result->numFrames()) / result->sampleRate, 1.0, 1e-4);
}

TEST(LinearResamplerTest, DownsamplingPreservesDurationInSeconds) {
    auto source = makeSineBuffer(48000.0, 440.0, 1.0);
    const auto result = resampleToSampleRate(source, 44100.0);

    EXPECT_DOUBLE_EQ(result->sampleRate, 44100.0);
    EXPECT_NEAR(static_cast<double>(result->numFrames()) / result->sampleRate, 1.0, 1e-4);
}

TEST(LinearResamplerTest, ResamplingPreservesPitchNotJustDuration) {
    // The decisive test: a naive "reinterpret these samples at the new
    // rate" would leave the frequency read back at
    // 440 * (48000/44100) ~= 479Hz after upsampling 44100->48000 — this
    // must still read as 440Hz, proving actual interpolation happened, not
    // just a relabeled sample rate.
    auto source = makeSineBuffer(44100.0, 440.0, 1.0);
    const auto result = resampleToSampleRate(source, 48000.0);

    EXPECT_NEAR(dominantFrequency(result->channels[0], result->sampleRate), 440.0, 5.0);
}

TEST(LinearResamplerTest, PreservesChannelCount) {
    auto source = makeSineBuffer(44100.0, 440.0, 0.2);
    source->channels.push_back(source->channels[0]);  // fake stereo: 2 identical channels

    const auto result = resampleToSampleRate(source, 48000.0);

    ASSERT_EQ(result->numChannels(), 2u);
    EXPECT_EQ(result->channels[0], result->channels[1]);
}

TEST(LinearResamplerTest, EmptySourcePreservesChannelCountAndTargetSampleRate) {
    auto source = std::make_shared<AudioSampleBuffer>();
    source->sampleRate = 48000.0;
    source->channels.resize(2);  // 2 channels, 0 frames

    const auto result = resampleToSampleRate(source, 44100.0);

    EXPECT_EQ(result->numChannels(), 2u);
    EXPECT_EQ(result->numFrames(), 0u);
    EXPECT_DOUBLE_EQ(result->sampleRate, 44100.0);
}

}  // namespace
}  // namespace daw::dsp::resampling
