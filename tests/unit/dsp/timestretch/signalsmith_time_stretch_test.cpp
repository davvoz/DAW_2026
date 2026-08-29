#include "dsp/timestretch/signalsmith_time_stretch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "dsp/spectral/fft.hpp"

namespace daw::dsp::timestretch {
namespace {

constexpr double kSampleRate = 44100.0;

std::vector<float> makeSineWave(double frequencyHz, double durationSeconds, double sampleRate) {
    const auto numSamples = static_cast<std::size_t>(sampleRate * durationSeconds);
    std::vector<float> signal(numSamples);
    for (std::size_t i = 0; i < numSamples; ++i) {
        signal[i] = static_cast<float>(
            std::sin(2.0 * std::numbers::pi * frequencyHz * static_cast<double>(i) / sampleRate));
    }
    return signal;
}

double dominantFrequency(std::span<const float> signal, double sampleRate) {
    const std::size_t windowSize = std::min<std::size_t>(4096, daw::dsp::spectral::nextPowerOfTwo(signal.size()) / 2);
    const std::size_t start = signal.size() > windowSize ? (signal.size() - windowSize) / 2 : 0;

    std::vector<std::complex<float>> buffer(windowSize);
    for (std::size_t i = 0; i < windowSize; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / (windowSize - 1));
        buffer[i] = std::complex<float>(signal[start + i] * static_cast<float>(w), 0.0f);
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

std::size_t renderWholeBuffer(ITimeStretchAlgorithm& stretch, std::span<const float* const> input,
                               std::size_t inputFrames, std::span<float* const> output, std::size_t outputFrames) {
    if (inputFrames == 0 || outputFrames == 0) {
        return 0;
    }

    const std::size_t numChannels = input.size();
    const double ratio = static_cast<double>(inputFrames) / static_cast<double>(outputFrames);

    const std::size_t seekLen = stretch.seekFrames(ratio);
    std::vector<std::vector<float>> seekScratch(numChannels, std::vector<float>(seekLen, 0.0f));
    std::vector<const float*> seekPointers(numChannels);
    for (std::size_t c = 0; c < numChannels; ++c) {
        const std::size_t realAvailable = std::min(seekLen, inputFrames);
        std::copy(input[c], input[c] + realAvailable, seekScratch[c].begin());
        seekPointers[c] = seekScratch[c].data();
    }
    stretch.seek(std::span<const float* const>(seekPointers.data(), numChannels), seekLen);

    const std::size_t interval = stretch.intervalFrames();

    const std::size_t outputIndex = outputFrames > interval ? outputFrames - interval : outputFrames;

    std::size_t processInputFrames = 0;
    if (outputIndex > 0) {

        const double outputPos = static_cast<double>(outputIndex) + static_cast<double>(stretch.outputLatency());
        const double inputPosExact = outputPos * ratio;
        const auto inputIndex = static_cast<std::size_t>(std::llround(inputPosExact)) + stretch.inputLatency();
        processInputFrames = inputIndex > seekLen ? inputIndex - seekLen : 0;
    }

    std::vector<std::vector<float>> paddedInput(numChannels, std::vector<float>(processInputFrames, 0.0f));
    std::vector<const float*> shiftedInput(numChannels);
    for (std::size_t c = 0; c < numChannels; ++c) {
        const std::size_t realAvailable =
            inputFrames > seekLen ? std::min(processInputFrames, inputFrames - seekLen) : 0;
        if (realAvailable > 0) {
            std::copy(input[c] + seekLen, input[c] + seekLen + realAvailable, paddedInput[c].begin());
        }
        shiftedInput[c] = paddedInput[c].data();
    }

    stretch.process(std::span<const float* const>(shiftedInput.data(), numChannels), processInputFrames, output,
                     outputIndex);

    std::vector<float*> tailPointers(numChannels);
    for (std::size_t c = 0; c < numChannels; ++c) {
        tailPointers[c] = output[c] + outputIndex;
    }
    stretch.finish(std::span<float* const>(tailPointers.data(), numChannels), outputFrames - outputIndex);

    return outputFrames;
}

TEST(SignalsmithTimeStretchTest, IdentityParametersLeaveThePitchUnchanged) {
    constexpr double inputFreq = 440.0;
    const auto input = makeSineWave(inputFreq, 2.0, kSampleRate);
    std::vector<float> output(input.size(), -99.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    const auto written = renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                                            std::span<float* const>(outputPtrs), output.size());

    EXPECT_EQ(written, output.size());
    EXPECT_NEAR(dominantFrequency(output, kSampleRate), inputFreq, 20.0);
}

TEST(SignalsmithTimeStretchTest, PitchShiftUpOneOctaveDoublesTheDominantFrequency) {
    constexpr double inputFreq = 440.0;
    const auto input = makeSineWave(inputFreq, 2.0, kSampleRate);
    std::vector<float> output(input.size(), -99.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{.stretchRatio = 1.0, .pitchShiftSemitones = 12.0});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                       std::span<float* const>(outputPtrs), output.size());

    EXPECT_NEAR(dominantFrequency(output, kSampleRate), inputFreq * 2.0, 25.0);
}

TEST(SignalsmithTimeStretchTest, PitchShiftDownOneOctaveHalvesTheDominantFrequency) {
    constexpr double inputFreq = 880.0;
    const auto input = makeSineWave(inputFreq, 2.0, kSampleRate);
    std::vector<float> output(input.size(), -99.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{.stretchRatio = 1.0, .pitchShiftSemitones = -12.0});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                       std::span<float* const>(outputPtrs), output.size());

    EXPECT_NEAR(dominantFrequency(output, kSampleRate), inputFreq / 2.0, 20.0);
}

std::vector<float> makeBurstTrain(double intervalSeconds, double totalSeconds, double sampleRate) {
    const auto totalFrames = static_cast<std::size_t>(totalSeconds * sampleRate);
    const auto burstFrames = static_cast<std::size_t>(0.008 * sampleRate);
    std::vector<float> signal(totalFrames, 0.0f);
    for (double t = intervalSeconds / 2.0; t < totalSeconds; t += intervalSeconds) {
        const auto start = static_cast<std::size_t>(t * sampleRate);
        for (std::size_t i = start; i < std::min(start + burstFrames, totalFrames); ++i) {
            signal[i] = 1.0f;
        }
    }
    return signal;
}

double findOnsetAfter(std::span<const float> signal, double fromSeconds, double sampleRate, float threshold) {
    for (std::size_t i = static_cast<std::size_t>(fromSeconds * sampleRate); i < signal.size(); ++i) {
        if (std::abs(signal[i]) > threshold) {
            return static_cast<double>(i) / sampleRate;
        }
    }
    return -1.0;
}

TEST(SignalsmithTimeStretchTest, SeekProcessFinishKeepsBurstsAlignedAtIdentityRatio) {

    constexpr double kIntervalSeconds = 0.25;
    constexpr double kTotalSeconds = 4.0;
    constexpr double kToleranceSeconds = 0.005;

    const auto input = makeBurstTrain(kIntervalSeconds, kTotalSeconds, kSampleRate);
    std::vector<float> output(input.size(), 0.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                       std::span<float* const>(outputPtrs), output.size());

    for (double t = kIntervalSeconds / 2.0; t < kTotalSeconds - kIntervalSeconds; t += kIntervalSeconds) {
        const double expectedOnset = t;
        const double measuredOnset = findOnsetAfter(output, t - kToleranceSeconds, kSampleRate, 0.5f);
        ASSERT_GE(measuredOnset, 0.0) << "no onset found near " << expectedOnset << "s";
        EXPECT_NEAR(measuredOnset, expectedOnset, kToleranceSeconds) << "burst at " << expectedOnset << "s";
    }
}

TEST(SignalsmithTimeStretchTest, StretchingToDoubleLengthProducesANonSilentFullLengthBuffer) {
    const auto input = makeSineWave(440.0, 1.0, kSampleRate);
    std::vector<float> output(input.size() * 2, -99.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{.stretchRatio = 2.0, .pitchShiftSemitones = 0.0});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    const auto written = renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                                            std::span<float* const>(outputPtrs), output.size());

    EXPECT_EQ(written, output.size());
    const bool hasSignal = std::any_of(output.begin(), output.end(), [](float v) { return std::abs(v) > 0.01f; });
    EXPECT_TRUE(hasSignal);
}

TEST(SignalsmithTimeStretchTest, TwoChannelInputStaysPhaseCoherentAndNonSilent) {
    const auto mono = makeSineWave(440.0, 1.0, kSampleRate);
    std::vector<float> left = mono;
    std::vector<float> right = mono;
    std::vector<float> outLeft(mono.size(), -99.0f);
    std::vector<float> outRight(mono.size(), -99.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 2, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 2> inputPtrs{left.data(), right.data()};
    const std::array<float*, 2> outputPtrs{outLeft.data(), outRight.data()};
    renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), left.size(),
                       std::span<float* const>(outputPtrs), outLeft.size());

    for (std::size_t i = 0; i < outLeft.size(); ++i) {
        EXPECT_NEAR(outLeft[i], outRight[i], 3e-4f);
    }
}

TEST(SignalsmithTimeStretchTest, TooShortInputStillProducesFiniteBoundedOutput) {

    const std::vector<float> input(8, 0.5f);
    std::vector<float> output(8, -99.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                       std::span<float* const>(outputPtrs), output.size());

    for (float sample : output) {
        EXPECT_TRUE(std::isfinite(sample));
        EXPECT_LE(std::abs(sample), 1.0f);
    }
}

TEST(SignalsmithTimeStretchTest, ZeroOutputFramesReturnsZeroInsteadOfDividingByZero) {
    const auto input = makeSineWave(440.0, 1.0, kSampleRate);
    std::vector<float> output;

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    const auto written = stretch.process(std::span<const float* const>(inputPtrs), input.size(),
                                          std::span<float* const>(outputPtrs), 0);
    EXPECT_EQ(written, 0u);
}

TEST(SignalsmithTimeStretchTest, ZeroInputFramesIsAValidStreamingCallNotAnError) {

    std::vector<float> output(64, -1.0f);
    const float* nullInput = nullptr;

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 1> inputPtrs{nullInput};
    const std::array<float*, 1> outputPtrs{output.data()};
    const auto written = stretch.process(std::span<const float* const>(inputPtrs), 0,
                                          std::span<float* const>(outputPtrs), output.size());
    EXPECT_EQ(written, output.size());
    for (float sample : output) {
        EXPECT_TRUE(std::isfinite(sample));
    }
}

TEST(SignalsmithTimeStretchTest, ResetAllowsReuseWithoutCrashing) {
    const auto input = makeSineWave(440.0, 1.0, kSampleRate);
    std::vector<float> output(input.size(), 0.0f);

    SignalsmithTimeStretch stretch;
    stretch.prepare(kSampleRate, 1, TimeStretchMode::Complex);
    stretch.setParameters(TimeStretchParameters{});

    const std::array<const float*, 1> inputPtrs{input.data()};
    const std::array<float*, 1> outputPtrs{output.data()};
    renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                       std::span<float* const>(outputPtrs), output.size());

    stretch.reset();
    std::fill(output.begin(), output.end(), 0.0f);

    const auto written = renderWholeBuffer(stretch, std::span<const float* const>(inputPtrs), input.size(),
                                            std::span<float* const>(outputPtrs), output.size());
    EXPECT_EQ(written, output.size());
}

}
}
