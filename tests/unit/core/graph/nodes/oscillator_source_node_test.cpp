#include "core/graph/nodes/oscillator_source_node.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <gtest/gtest.h>

namespace daw::core::graph::nodes {
namespace {

constexpr std::uint32_t kNumFrames = 256;
constexpr double kSampleRate = 48000.0;

class OscillatorSourceNodeTest : public ::testing::Test {
protected:
    OscillatorSourceNodeTest() : output_(kNumFrames, -2.0f) {
        outputPointers_ = {output_.data()};
        context_.inputs = {};  // source node: no inputs
        context_.outputs = std::span<float* const>(outputPointers_.data(), outputPointers_.size());
        context_.numFrames = kNumFrames;
        context_.sampleRate = kSampleRate;
    }

    std::vector<float> output_;
    std::vector<float*> outputPointers_;
    AudioBlockContext context_;
};

TEST_F(OscillatorSourceNodeTest, ReportsNoInputsOneMonoOutput) {
    OscillatorSourceNode node;
    EXPECT_EQ(node.numInputChannels(), 0u);
    EXPECT_EQ(node.numOutputChannels(), 1u);
}

TEST_F(OscillatorSourceNodeTest, ProducesABoundedNonSilentSignal) {
    OscillatorSourceNode node(440.0f);
    node.process(context_);
    bool hasNonZeroSample = false;
    for (float sample : output_) {
        EXPECT_LE(std::abs(sample), 1.0f);
        if (sample != 0.0f) {
            hasNonZeroSample = true;
        }
    }
    EXPECT_TRUE(hasNonZeroSample);
}

TEST_F(OscillatorSourceNodeTest, PhaseIsContinuousAcrossBlocks) {
    OscillatorSourceNode node(440.0f);
    node.process(context_);
    const float lastSampleOfFirstBlock = output_.back();

    std::vector<float> secondBlock(kNumFrames, -2.0f);
    std::vector<float*> secondPointers{secondBlock.data()};
    AudioBlockContext secondContext = context_;
    secondContext.outputs = std::span<float* const>(secondPointers.data(), secondPointers.size());
    node.process(secondContext);

    // A discontinuity would show up as a large jump; at 440Hz/48kHz the
    // per-sample step is small, so consecutive samples across the block
    // boundary should be close together, not an arbitrary reset to 0.
    EXPECT_NEAR(lastSampleOfFirstBlock, secondBlock.front(), 0.05f);
}

TEST_F(OscillatorSourceNodeTest, OutOfRangeFrequencyIsClampedInsteadOfMisbehaving) {
    OscillatorSourceNode node;
    node.setParameterRealtime(OscillatorSourceNode::kFrequencyParameter, 1'000'000'000.0f);
    node.process(context_);
    for (float sample : output_) {
        EXPECT_LE(std::abs(sample), 1.0f);
    }
}

}  // namespace
}  // namespace daw::core::graph::nodes
