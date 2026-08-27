#include "core/graph/nodes/pan_node.hpp"

#include <cmath>
#include <vector>

#include <gtest/gtest.h>

namespace daw::core::graph::nodes {
namespace {

constexpr std::uint32_t kNumFrames = 8;

class PanNodeTest : public ::testing::Test {
protected:
    PanNodeTest() : input_(kNumFrames, 1.0f), left_(kNumFrames, -1.0f), right_(kNumFrames, -1.0f) {
        inputPointers_ = {input_.data()};
        outputPointers_ = {left_.data(), right_.data()};
        context_.inputs = std::span<const float* const>(inputPointers_.data(), inputPointers_.size());
        context_.outputs = std::span<float* const>(outputPointers_.data(), outputPointers_.size());
        context_.numFrames = kNumFrames;
        context_.sampleRate = 48000.0;
    }

    std::vector<float> input_;
    std::vector<float> left_;
    std::vector<float> right_;
    std::vector<const float*> inputPointers_;
    std::vector<float*> outputPointers_;
    AudioBlockContext context_;
};

TEST_F(PanNodeTest, ReportsMonoInStereoOut) {
    PanNode node;
    EXPECT_EQ(node.numInputChannels(), 1u);
    EXPECT_EQ(node.numOutputChannels(), 2u);
}

TEST_F(PanNodeTest, CenterPanSplitsEquallyWithEqualPowerLaw) {
    PanNode node(0.0f);
    node.process(context_);
    for (std::uint32_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(left_[i], right_[i], 1e-5f);
        EXPECT_NEAR(left_[i], static_cast<float>(std::sqrt(0.5)), 1e-4f);
    }
}

TEST_F(PanNodeTest, FullLeftSilencesRightChannel) {
    PanNode node(-1.0f);
    node.process(context_);
    for (std::uint32_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(left_[i], 1.0f, 1e-4f);
        EXPECT_NEAR(right_[i], 0.0f, 1e-4f);
    }
}

TEST_F(PanNodeTest, FullRightSilencesLeftChannel) {
    PanNode node(1.0f);
    node.process(context_);
    for (std::uint32_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(left_[i], 0.0f, 1e-4f);
        EXPECT_NEAR(right_[i], 1.0f, 1e-4f);
    }
}

TEST_F(PanNodeTest, OutOfRangePanIsClamped) {
    PanNode node;
    node.setParameterRealtime(PanNode::kPanParameter, 50.0f);  // way past +1.0
    node.process(context_);
    for (std::uint32_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(right_[i], 1.0f, 1e-4f);
        EXPECT_NEAR(left_[i], 0.0f, 1e-4f);
    }
}

}  // namespace
}  // namespace daw::core::graph::nodes
