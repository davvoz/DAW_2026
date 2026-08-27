#include "core/graph/nodes/gain_node.hpp"

#include <vector>

#include <gtest/gtest.h>

namespace daw::core::graph::nodes {
namespace {

constexpr std::uint32_t kNumFrames = 8;
constexpr std::uint32_t kNumChannels = 2;

class GainNodeTest : public ::testing::Test {
protected:
    GainNodeTest()
        : inputStorage_(kNumChannels, std::vector<float>(kNumFrames, 1.0f)),
          outputStorage_(kNumChannels, std::vector<float>(kNumFrames, -1.0f)) {
        for (std::uint32_t c = 0; c < kNumChannels; ++c) {
            inputPointers_.push_back(inputStorage_[c].data());
            outputPointers_.push_back(outputStorage_[c].data());
        }
        context_.inputs = std::span<const float* const>(inputPointers_.data(), inputPointers_.size());
        context_.outputs = std::span<float* const>(outputPointers_.data(), outputPointers_.size());
        context_.numFrames = kNumFrames;
        context_.sampleRate = 48000.0;
    }

    std::vector<std::vector<float>> inputStorage_;
    std::vector<std::vector<float>> outputStorage_;
    std::vector<const float*> inputPointers_;
    std::vector<float*> outputPointers_;
    AudioBlockContext context_;
};

TEST_F(GainNodeTest, ReportsRequestedChannelCountOnBothPorts) {
    GainNode node(kNumChannels);
    EXPECT_EQ(node.numInputChannels(), kNumChannels);
    EXPECT_EQ(node.numOutputChannels(), kNumChannels);
}

TEST_F(GainNodeTest, UnityGainIsTransparent) {
    GainNode node(kNumChannels, 1.0f);
    node.process(context_);
    for (const auto& channel : outputStorage_) {
        for (float sample : channel) {
            EXPECT_FLOAT_EQ(sample, 1.0f);
        }
    }
}

TEST_F(GainNodeTest, SetGainParameterScalesOutput) {
    GainNode node(kNumChannels, 1.0f);
    node.setParameterRealtime(GainNode::kGainParameter, 0.5f);
    node.process(context_);
    for (const auto& channel : outputStorage_) {
        for (float sample : channel) {
            EXPECT_FLOAT_EQ(sample, 0.5f);
        }
    }
}

TEST_F(GainNodeTest, UnknownParameterIdIsIgnored) {
    GainNode node(kNumChannels, 1.0f);
    node.setParameterRealtime(NodeParameterId{99}, 0.5f);
    node.process(context_);
    for (const auto& channel : outputStorage_) {
        for (float sample : channel) {
            EXPECT_FLOAT_EQ(sample, 1.0f);  // unchanged
        }
    }
}

TEST_F(GainNodeTest, OutOfRangeGainIsClampedToASafeMaximum) {
    GainNode node(kNumChannels, 1.0f);
    node.setParameterRealtime(GainNode::kGainParameter, 1000.0f);
    node.process(context_);
    for (const auto& channel : outputStorage_) {
        for (float sample : channel) {
            EXPECT_LE(sample, 2.0f);
        }
    }
}

}  // namespace
}  // namespace daw::core::graph::nodes
