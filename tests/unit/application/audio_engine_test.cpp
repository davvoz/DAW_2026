#include "application/audio_engine.hpp"

#include <algorithm>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "core/graph/nodes/gain_node.hpp"
#include "core/graph/nodes/oscillator_source_node.hpp"

namespace daw::application {
namespace {

using daw::core::graph::NodeId;
using daw::core::graph::nodes::GainNode;
using daw::core::graph::nodes::OscillatorSourceNode;

constexpr std::uint32_t kNumFrames = 256;
constexpr double kSampleRate = 48000.0;

class AudioEngineTest : public ::testing::Test {
protected:
    AudioEngineTest() : engine_(kNumFrames), channelA_(kNumFrames, -1.0f), channelB_(kNumFrames, -1.0f) {
        oscId_ = engine_.graph().addNode(std::make_unique<OscillatorSourceNode>(440.0f));
        gainId_ = engine_.graph().addNode(std::make_unique<GainNode>(1, 0.2f));
        engine_.graph().connect(oscId_, gainId_);
        engine_.graph().setMaster(gainId_);
        EXPECT_TRUE(engine_.graph().build());
        engine_.prepare(kSampleRate);
        pointers_ = {channelA_.data(), channelB_.data()};
    }

    void process() { engine_.onAudioBlock(std::span<float* const>(pointers_.data(), pointers_.size()), kNumFrames); }

    [[nodiscard]] bool masterChannelSilent() const {
        return std::all_of(channelA_.begin(), channelA_.end(), [](float v) { return v == 0.0f; });
    }

    AudioEngine engine_;
    NodeId oscId_{};
    NodeId gainId_{};
    std::vector<float> channelA_;
    std::vector<float> channelB_;
    std::vector<float*> pointers_;
};

TEST_F(AudioEngineTest, ProducesSilenceBeforePlay) {
    process();
    EXPECT_TRUE(masterChannelSilent());
}

TEST_F(AudioEngineTest, PlayCommandTakesEffectWithinTheSameBlock) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    EXPECT_FALSE(masterChannelSilent());
}

TEST_F(AudioEngineTest, UnconnectedExtraChannelStaysSilentEvenWhilePlaying) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    // The graph's master (gainId_) is mono; the engine must not leave the
    // second device channel with garbage just because the graph didn't
    // produce anything for it.
    EXPECT_TRUE(std::all_of(channelB_.begin(), channelB_.end(), [](float v) { return v == 0.0f; }));
}

TEST_F(AudioEngineTest, StopCommandSilencesOutputAgain) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    ASSERT_FALSE(masterChannelSilent());

    ASSERT_TRUE(engine_.postCommand(StopCommand{}));
    process();
    EXPECT_TRUE(masterChannelSilent());
}

TEST_F(AudioEngineTest, PlayheadAdvancesOnlyWhilePlaying) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    const auto stateAfterFirstBlock = engine_.latestState();
    ASSERT_TRUE(stateAfterFirstBlock.has_value());
    EXPECT_EQ(stateAfterFirstBlock->playheadFrames, kNumFrames);
    EXPECT_TRUE(stateAfterFirstBlock->isPlaying);

    ASSERT_TRUE(engine_.postCommand(StopCommand{}));
    process();
    const auto stateAfterStop = engine_.latestState();
    ASSERT_TRUE(stateAfterStop.has_value());
    EXPECT_EQ(stateAfterStop->playheadFrames, kNumFrames);  // unchanged while stopped
    EXPECT_FALSE(stateAfterStop->isPlaying);
}

TEST_F(AudioEngineTest, SetNodeParameterCommandReachesTheTargetedNode) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    ASSERT_TRUE(engine_.postCommand(SetNodeParameterCommand{gainId_, GainNode::kGainParameter, 0.5f}));
    process();

    const auto state = engine_.latestState();
    ASSERT_TRUE(state.has_value());
    EXPECT_NEAR(state->peakLevel, 0.5f, 0.05f);
}

TEST_F(AudioEngineTest, SetNodeParameterCommandTargetingAWrongNodeIdDoesNotAffectPlayback) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    ASSERT_TRUE(engine_.postCommand(SetNodeParameterCommand{static_cast<NodeId>(999), GainNode::kGainParameter, 0.5f}));
    process();

    const auto state = engine_.latestState();
    ASSERT_TRUE(state.has_value());
    EXPECT_NEAR(state->peakLevel, 0.2f, 0.05f);  // original gain, unaffected
}

TEST_F(AudioEngineTest, LatestStateReturnsNulloptWhenNothingNewWasPublished) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    ASSERT_TRUE(engine_.latestState().has_value());
    EXPECT_FALSE(engine_.latestState().has_value());  // already drained
}

}  // namespace
}  // namespace daw::application
