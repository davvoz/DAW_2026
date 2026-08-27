#include "dsp/warping/onset_detector.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <gtest/gtest.h>

namespace daw::dsp::warping {
namespace {

constexpr double kSampleRate = 44100.0;

TEST(OnsetDetectorTest, SilenceProducesNoOnsets) {
    const std::vector<float> signal(static_cast<std::size_t>(kSampleRate), 0.0f);
    OnsetDetector detector;
    EXPECT_TRUE(detector.detectOnsets(signal, kSampleRate).empty());
}

TEST(OnsetDetectorTest, EmptySignalProducesNoNoveltyOrOnsets) {
    OnsetDetector detector;
    EXPECT_TRUE(detector.computeNoveltyFunction({}, kSampleRate).empty());
    EXPECT_TRUE(detector.detectOnsets({}, kSampleRate).empty());
}

TEST(OnsetDetectorTest, DetectsImpulsesNearTheirKnownPositions) {
    constexpr double durationSeconds = 2.0;
    const std::size_t numSamples = static_cast<std::size_t>(kSampleRate * durationSeconds);
    std::vector<float> signal(numSamples, 0.0f);

    const std::vector<double> trueOnsetTimes = {0.5, 1.0, 1.5};
    for (double t : trueOnsetTimes) {
        signal[static_cast<std::size_t>(t * kSampleRate)] = 1.0f;
    }

    OnsetDetector detector;
    const auto detected = detector.detectOnsets(signal, kSampleRate);

    ASSERT_FALSE(detected.empty());
    for (double trueTime : trueOnsetTimes) {
        const bool foundNearby = std::any_of(detected.begin(), detected.end(),
                                              [&](double t) { return std::abs(t - trueTime) < 0.05; });
        EXPECT_TRUE(foundNearby) << "no onset detected near t=" << trueTime;
    }
    EXPECT_LT(detected.size(), trueOnsetTimes.size() + 5)
        << "far more onsets detected than impulses present: threshold is likely too permissive";
}

TEST(OnsetDetectorTest, NoveltyFunctionLengthMatchesExpectedFrameCount) {
    const std::vector<float> signal(2048, 0.0f);
    OnsetDetector detector({.fftSize = 1024, .hopSize = 512});
    const auto novelty = detector.computeNoveltyFunction(signal, kSampleRate);
    EXPECT_EQ(novelty.size(), (signal.size() + 512 - 1) / 512);
}

}  // namespace
}  // namespace daw::dsp::warping
