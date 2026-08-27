#include "dsp/spectral/fft.hpp"

#include <cmath>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

namespace daw::dsp::spectral {
namespace {

TEST(FftTest, IsPowerOfTwoDetectsCorrectly) {
    EXPECT_FALSE(isPowerOfTwo(0));
    EXPECT_TRUE(isPowerOfTwo(1));
    EXPECT_TRUE(isPowerOfTwo(64));
    EXPECT_FALSE(isPowerOfTwo(5));
    EXPECT_FALSE(isPowerOfTwo(100));
}

TEST(FftTest, NextPowerOfTwoRoundsUp) {
    EXPECT_EQ(nextPowerOfTwo(1), 1u);
    EXPECT_EQ(nextPowerOfTwo(5), 8u);
    EXPECT_EQ(nextPowerOfTwo(8), 8u);
    EXPECT_EQ(nextPowerOfTwo(1025), 2048u);
}

TEST(FftTest, ForwardThenInverseRoundTrips) {
    constexpr std::size_t n = 64;
    std::vector<std::complex<float>> data(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double value = std::sin(2.0 * std::numbers::pi * 3.0 * static_cast<double>(i) / n) +
                              0.3 * std::cos(2.0 * std::numbers::pi * 11.0 * static_cast<double>(i) / n);
        data[i] = std::complex<float>(static_cast<float>(value), 0.0f);
    }
    const auto original = data;

    forwardFft(data);
    inverseFft(data);

    for (std::size_t i = 0; i < n; ++i) {
        EXPECT_NEAR(data[i].real(), original[i].real(), 1e-4f);
        EXPECT_NEAR(data[i].imag(), original[i].imag(), 1e-4f);
    }
}

TEST(FftTest, PureSineConcentratesEnergyInTheExpectedBin) {
    constexpr std::size_t n = 64;
    constexpr std::size_t targetBin = 5;
    std::vector<std::complex<float>> data(n);
    for (std::size_t i = 0; i < n; ++i) {
        data[i] = std::complex<float>(
            static_cast<float>(std::sin(2.0 * std::numbers::pi * targetBin * static_cast<double>(i) / n)), 0.0f);
    }

    forwardFft(data);

    std::size_t peakBin = 0;
    float peakMagnitude = 0.0f;
    for (std::size_t i = 0; i < n / 2; ++i) {
        const float magnitude = std::abs(data[i]);
        if (magnitude > peakMagnitude) {
            peakMagnitude = magnitude;
            peakBin = i;
        }
    }
    EXPECT_EQ(peakBin, targetBin);
}

TEST(FftTest, ParsevalTheoremHoldsWithinTolerance) {
    constexpr std::size_t n = 128;
    std::vector<std::complex<float>> data(n);
    for (std::size_t i = 0; i < n; ++i) {
        data[i] = std::complex<float>(static_cast<float>(i % 7) - 3.0f, 0.0f);
    }

    double timeEnergy = 0.0;
    for (const auto& sample : data) {
        timeEnergy += std::norm(sample);
    }

    forwardFft(data);

    double freqEnergy = 0.0;
    for (const auto& sample : data) {
        freqEnergy += std::norm(sample);
    }
    freqEnergy /= static_cast<double>(n);

    EXPECT_NEAR(timeEnergy, freqEnergy, timeEnergy * 1e-3);
}

}  // namespace
}  // namespace daw::dsp::spectral
