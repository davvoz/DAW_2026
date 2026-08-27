#include "dsp/metronome/click_synth.hpp"

#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "dsp/spectral/fft.hpp"

namespace daw::dsp::metronome {
namespace {

constexpr double kSampleRate = 48000.0;

// Dominant frequency (Hz) of a Hann-windowed, zero-padded FFT of `signal`.
// Windows over the whole (short, transient) signal rather than a middle
// segment — unlike a sustained tone, a click's energy is concentrated at
// the start, so a middle-segment window (as used for the Fase 5 time
// -stretch tests) would land on near-silence.
double dominantFrequency(std::span<const float> signal, double sampleRate) {
    const std::size_t windowSize = daw::dsp::spectral::nextPowerOfTwo(signal.size());
    std::vector<std::complex<float>> buffer(windowSize, std::complex<float>(0.0f, 0.0f));
    for (std::size_t i = 0; i < signal.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                                                static_cast<double>(signal.size() - 1));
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

TEST(ClickSynthTest, AccentClickIsHigherPitchedThanRegularClick) {
    std::vector<float> accentClick(2000, -99.0f);
    std::vector<float> regularClick(2000, -99.0f);
    synthesizeClick(accentClick, kSampleRate, true);
    synthesizeClick(regularClick, kSampleRate, false);

    const double accentFreq = dominantFrequency(accentClick, kSampleRate);
    const double regularFreq = dominantFrequency(regularClick, kSampleRate);
    EXPECT_GT(accentFreq, regularFreq);
    EXPECT_NEAR(accentFreq, 1567.0, 50.0);
    EXPECT_NEAR(regularFreq, 1046.5, 50.0);
}

TEST(ClickSynthTest, DecaysToNearSilenceByEndOfBuffer) {
    std::vector<float> click(2000, -99.0f);
    synthesizeClick(click, kSampleRate, true);

    EXPECT_NEAR(click.front(), 0.0f, 1e-6f);  // sin(0) == 0, envelope starts at 1.0
    for (std::size_t i = click.size() - 100; i < click.size(); ++i) {
        EXPECT_LT(std::abs(click[i]), 0.01f);
    }
}

TEST(ClickSynthTest, EmptyOutputOrInvalidSampleRateDoesNotCrash) {
    std::vector<float> empty;
    synthesizeClick(empty, kSampleRate, true);  // must not crash
    EXPECT_TRUE(empty.empty());

    std::vector<float> click(16, -99.0f);
    synthesizeClick(click, 0.0, true);
    for (float sample : click) {
        EXPECT_FLOAT_EQ(sample, -99.0f);  // untouched: invalid sample rate is a no-op
    }
}

}  // namespace
}  // namespace daw::dsp::metronome
