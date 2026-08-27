#include "dsp/looping/loop_crossfade.hpp"

#include <cmath>
#include <vector>

#include <gtest/gtest.h>

namespace daw::dsp::looping {
namespace {

constexpr std::size_t kLength = 16;

TEST(LoopCrossfadeTest, StartsAtTailAndEndsAtHead) {
    const std::vector<float> tail(kLength, 1.0f);
    const std::vector<float> head(kLength, 1.0f);
    std::vector<float> output(kLength, -99.0f);

    applyEqualPowerCrossfade(tail, head, output);

    EXPECT_NEAR(output.front(), tail.front(), 1e-5f);
    EXPECT_NEAR(output.back(), head.back(), 1e-5f);
}

TEST(LoopCrossfadeTest, TailOnlyProducesAMonotonicallyDecreasingCosineFade) {
    const std::vector<float> tail(kLength, 1.0f);
    const std::vector<float> head(kLength, 0.0f);
    std::vector<float> output(kLength, -99.0f);

    applyEqualPowerCrossfade(tail, head, output);

    EXPECT_NEAR(output.front(), 1.0f, 1e-5f);
    EXPECT_NEAR(output.back(), 0.0f, 1e-4f);
    for (std::size_t i = 1; i < kLength; ++i) {
        EXPECT_LE(output[i], output[i - 1] + 1e-6f);
    }
}

TEST(LoopCrossfadeTest, HeadOnlyProducesAMonotonicallyIncreasingSineFade) {
    const std::vector<float> tail(kLength, 0.0f);
    const std::vector<float> head(kLength, 1.0f);
    std::vector<float> output(kLength, -99.0f);

    applyEqualPowerCrossfade(tail, head, output);

    EXPECT_NEAR(output.front(), 0.0f, 1e-4f);
    EXPECT_NEAR(output.back(), 1.0f, 1e-5f);
    for (std::size_t i = 1; i < kLength; ++i) {
        EXPECT_GE(output[i], output[i - 1] - 1e-6f);
    }
}

TEST(LoopCrossfadeTest, ZeroLengthDoesNothing) {
    const std::vector<float> empty;
    std::vector<float> output;
    applyEqualPowerCrossfade(empty, empty, output);  // must not crash
    EXPECT_TRUE(output.empty());
}

TEST(LoopCrossfadeTest, SingleSampleDoesNotDivideByZero) {
    const std::vector<float> tail{1.0f};
    const std::vector<float> head{0.5f};
    std::vector<float> output{-99.0f};
    applyEqualPowerCrossfade(tail, head, output);
    EXPECT_TRUE(std::isfinite(output[0]));
}

}  // namespace
}  // namespace daw::dsp::looping
