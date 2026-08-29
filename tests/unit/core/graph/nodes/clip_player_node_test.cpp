#include "core/graph/nodes/clip_player_node.hpp"

#include <vector>

#include <gtest/gtest.h>

namespace daw::core::graph::nodes {
namespace {

using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::AudioBlockContext;

constexpr double kSampleRate = 48000.0;

std::shared_ptr<AudioSampleBuffer> makeRampBuffer(std::size_t numFrames, std::size_t numChannels = 1) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    for (std::size_t c = 0; c < numChannels; ++c) {
        std::vector<float> channel(numFrames);
        for (std::size_t i = 0; i < numFrames; ++i) {
            channel[i] = static_cast<float>(i) + static_cast<float>(c) * 1000.0f;
        }
        buffer->channels.push_back(std::move(channel));
    }
    return buffer;
}

TEST(ClipPlayerNodeTest, SilentBeforeClipStart) {
    ClipPlayerNode node(makeRampBuffer(100), 1.0, false);
    std::vector<float> output(10, -99.0f);
    std::vector<float*> outputs{output.data()};

    AudioBlockContext context;
    context.outputs = std::span<float* const>(outputs.data(), outputs.size());
    context.numFrames = 10;
    context.sampleRate = kSampleRate;
    context.transport.positionSeconds = 0.0;

    node.process(context);
    for (float sample : output) {
        EXPECT_FLOAT_EQ(sample, 0.0f);
    }
}

TEST(ClipPlayerNodeTest, PlaysBufferContentDuringActiveRange) {
    ClipPlayerNode node(makeRampBuffer(100), 0.0, false);
    std::vector<float> output(10, -99.0f);
    std::vector<float*> outputs{output.data()};

    AudioBlockContext context;
    context.outputs = std::span<float* const>(outputs.data(), outputs.size());
    context.numFrames = 10;
    context.sampleRate = kSampleRate;
    context.transport.positionSeconds = 0.0;

    node.process(context);
    for (std::size_t i = 0; i < 10; ++i) {
        EXPECT_FLOAT_EQ(output[i], static_cast<float>(i));
    }
}

TEST(ClipPlayerNodeTest, SilentAfterClipEndWhenNotLooping) {
    ClipPlayerNode node(makeRampBuffer(100), 0.0, false);
    std::vector<float> output(10, -99.0f);
    std::vector<float*> outputs{output.data()};

    AudioBlockContext context;
    context.outputs = std::span<float* const>(outputs.data(), outputs.size());
    context.numFrames = 10;
    context.sampleRate = kSampleRate;

    context.transport.positionSeconds = 1.0;

    node.process(context);
    for (float sample : output) {
        EXPECT_FLOAT_EQ(sample, 0.0f);
    }
}

TEST(ClipPlayerNodeTest, LoopingWrapsReadIndexModuloBufferLength) {
    constexpr std::size_t kBufferFrames = 10;
    ClipPlayerNode node(makeRampBuffer(kBufferFrames), 0.0, true);

    std::vector<float> output(25, -99.0f);
    std::vector<float*> outputs{output.data()};

    AudioBlockContext context;
    context.outputs = std::span<float* const>(outputs.data(), outputs.size());
    context.numFrames = 25;
    context.sampleRate = kSampleRate;
    context.transport.positionSeconds = 0.0;

    node.process(context);
    for (std::size_t i = 0; i < 25; ++i) {
        EXPECT_FLOAT_EQ(output[i], static_cast<float>(i % kBufferFrames));
    }
}

TEST(ClipPlayerNodeTest, RepeatedBlockAdvanceNeverDuplicatesOrSkipsASample) {

    constexpr std::size_t kBlockFrames = 512;
    constexpr std::size_t kNumBlocks = 200;
    constexpr std::size_t kTotalFrames = kBlockFrames * kNumBlocks;

    ClipPlayerNode node(makeRampBuffer(kTotalFrames), 0.0, false);

    double positionSeconds = 0.0;
    for (std::size_t block = 0; block < kNumBlocks; ++block) {
        std::vector<float> output(kBlockFrames, -99.0f);
        std::vector<float*> outputs{output.data()};

        AudioBlockContext context;
        context.outputs = std::span<float* const>(outputs.data(), outputs.size());
        context.numFrames = static_cast<std::uint32_t>(kBlockFrames);
        context.sampleRate = kSampleRate;
        context.transport.positionSeconds = positionSeconds;

        node.process(context);

        for (std::size_t i = 0; i < kBlockFrames; ++i) {
            const auto expected = static_cast<float>(block * kBlockFrames + i);
            ASSERT_FLOAT_EQ(output[i], expected) << "block " << block << " frame " << i;
        }

        positionSeconds += static_cast<double>(kBlockFrames) / kSampleRate;
    }
}

TEST(ClipPlayerNodeTest, MultiChannelOutputReadsEachChannelIndependently) {
    ClipPlayerNode node(makeRampBuffer(50, 2), 0.0, false);
    EXPECT_EQ(node.numOutputChannels(), 2u);

    std::vector<float> outputA(5, -99.0f);
    std::vector<float> outputB(5, -99.0f);
    std::vector<float*> outputs{outputA.data(), outputB.data()};

    AudioBlockContext context;
    context.outputs = std::span<float* const>(outputs.data(), outputs.size());
    context.numFrames = 5;
    context.sampleRate = kSampleRate;
    context.transport.positionSeconds = 0.0;

    node.process(context);
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_FLOAT_EQ(outputA[i], static_cast<float>(i));
        EXPECT_FLOAT_EQ(outputB[i], static_cast<float>(i) + 1000.0f);
    }
}

}
}
