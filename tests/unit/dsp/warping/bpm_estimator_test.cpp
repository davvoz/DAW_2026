#include "dsp/warping/bpm_estimator.hpp"

#include <vector>

#include <gtest/gtest.h>

#include "dsp/warping/onset_detector.hpp"

namespace daw::dsp::warping {
namespace {

constexpr double kSampleRate = 44100.0;

TEST(BpmEstimatorTest, ReturnsNulloptForTooShortNoveltyFunction) {
    const std::vector<float> tiny(3, 0.0f);
    BpmEstimator estimator;
    EXPECT_FALSE(estimator.estimateBpm(tiny, kSampleRate, 512).has_value());
}

TEST(BpmEstimatorTest, ReturnsNulloptForZeroHopSize) {
    const std::vector<float> novelty(100, 1.0f);
    BpmEstimator estimator;
    EXPECT_FALSE(estimator.estimateBpm(novelty, kSampleRate, 0).has_value());
}

TEST(BpmEstimatorTest, EstimatesKnownTempoFromASyntheticClickTrack) {
    constexpr double bpm = 120.0;
    constexpr double beatPeriodSeconds = 60.0 / bpm;
    constexpr double durationSeconds = 8.0;  // 16 beats: enough periods for the fundamental to dominate
    const std::size_t numSamples = static_cast<std::size_t>(kSampleRate * durationSeconds);
    std::vector<float> signal(numSamples, 0.0f);
    for (double t = 0.0; t < durationSeconds; t += beatPeriodSeconds) {
        const auto index = static_cast<std::size_t>(t * kSampleRate);
        if (index < signal.size()) {
            signal[index] = 1.0f;
        }
    }

    OnsetDetector onsetDetector;
    const auto novelty = onsetDetector.computeNoveltyFunction(signal, kSampleRate);
    ASSERT_FALSE(novelty.empty());

    BpmEstimator estimator;
    const auto estimated = estimator.estimateBpm(novelty, kSampleRate, onsetDetector.config().hopSize);

    ASSERT_TRUE(estimated.has_value());
    EXPECT_NEAR(*estimated, bpm, 2.0);
}

}  // namespace
}  // namespace daw::dsp::warping
