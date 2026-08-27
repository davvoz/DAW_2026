#include "application/mixer.hpp"

#include <memory>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "application/graph_engine.hpp"
#include "core/graph/i_audio_graph_node.hpp"

namespace daw::application {
namespace {

using daw::core::graph::AudioBlockContext;
using daw::core::graph::IAudioGraphNode;
using daw::core::graph::NodeParameterId;
using daw::core::graph::TransportSnapshot;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannelId;

constexpr std::uint32_t kMaxFramesPerBlock = 256;
constexpr std::uint32_t kNumFrames = 32;
constexpr double kSampleRate = 48000.0;

// Constant-value source, any channel count — makes summed/panned/muted
// results exactly predictable, same style as GraphEngineTest's own
// ConstantSourceNode.
class ConstantSourceNode final : public IAudioGraphNode {
public:
    ConstantSourceNode(std::uint32_t numChannels, float value) : numChannels_(numChannels), value_(value) {}
    void process(const AudioBlockContext& context) noexcept override {
        for (std::uint32_t c = 0; c < numChannels_; ++c) {
            float* out = context.outputs[c];
            for (std::uint32_t i = 0; i < context.numFrames; ++i) {
                out[i] = value_;
            }
        }
    }
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return numChannels_; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    std::uint32_t numChannels_;
    float value_;
};

class MixerTest : public ::testing::Test {
protected:
    MixerTest()
        : engine_(kMaxFramesPerBlock),
          mixer_(engine_),
          outputL_(kNumFrames, -99.0f),
          outputR_(kNumFrames, -99.0f) {
        engine_.prepare(kSampleRate);
    }

    void apply(const std::vector<SetNodeParameterCommand>& commands) {
        for (const auto& command : commands) {
            engine_.routeParameterCommand(command.nodeId, command.parameterId, command.value);
        }
    }

    void process() {
        outputPointers_ = {outputL_.data(), outputR_.data()};
        engine_.processBlock(std::span<float* const>(outputPointers_.data(), outputPointers_.size()), kNumFrames,
                              TransportSnapshot{});
    }

    GraphEngine engine_;
    Mixer mixer_;
    std::vector<float> outputL_;
    std::vector<float> outputR_;
    std::vector<float*> outputPointers_;
};

// Equal-power center pan (PanNode's default): cos(pi/4) == sin(pi/4).
constexpr float kCenterPanGain = 0.70710678f;

TEST_F(MixerTest, MonoChannelGetsPannedToCenterByDefault) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    const MixerChannelId channel = mixer_.addChannel("Track 1", /*numInputChannels=*/1, master);
    engine_.connect(engine_.addNode(std::make_unique<ConstantSourceNode>(1, 0.5f)), mixer_.channelInput(channel));
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process();

    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 0.5f * kCenterPanGain, 1e-5f);
        EXPECT_NEAR(outputR_[i], 0.5f * kCenterPanGain, 1e-5f);
    }
}

TEST_F(MixerTest, StereoChannelHasNoPanNodeAndPassesThroughAtUnityGain) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    const MixerChannelId channel = mixer_.addChannel("Stereo In", /*numInputChannels=*/2, master);
    const auto source = engine_.addNode(std::make_unique<ConstantSourceNode>(2, 0.5f));
    engine_.connect(source, mixer_.channelInput(channel));
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    // setChannelPan() must be a documented no-op: there is no PanNode to address.
    EXPECT_TRUE(mixer_.setChannelPan(channel, 1.0f).empty());

    process();

    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 0.5f, 1e-5f);
        EXPECT_NEAR(outputR_[i], 0.5f, 1e-5f);
    }
}

TEST_F(MixerTest, ChannelRoutedThroughAGroupBusReachesMaster) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    const MixerBusId group = mixer_.addBus("Group", 2, master);
    const MixerChannelId channel = mixer_.addChannel("Track 1", 2, group);
    engine_.connect(engine_.addNode(std::make_unique<ConstantSourceNode>(2, 0.25f)), mixer_.channelInput(channel));
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process();

    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 0.25f, 1e-5f);
    }
}

TEST_F(MixerTest, MutingAChannelSilencesItAtMaster) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    const MixerChannelId channel = mixer_.addChannel("Track 1", 2, master);
    engine_.connect(engine_.addNode(std::make_unique<ConstantSourceNode>(2, 1.0f)), mixer_.channelInput(channel));
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    apply(mixer_.setChannelMute(channel, true));
    process();

    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 0.0f, 1e-5f);
    }
}

TEST_F(MixerTest, SoloingOneChannelSilencesTheOtherEvenThoughNeitherIsMuted) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    const MixerChannelId channelA = mixer_.addChannel("A", 2, master);
    const MixerChannelId channelB = mixer_.addChannel("B", 2, master);
    engine_.connect(engine_.addNode(std::make_unique<ConstantSourceNode>(2, 1.0f)), mixer_.channelInput(channelA));
    engine_.connect(engine_.addNode(std::make_unique<ConstantSourceNode>(2, 1.0f)), mixer_.channelInput(channelB));
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process();
    for (std::size_t i = 0; i < kNumFrames; ++i) {
        ASSERT_NEAR(outputL_[i], 2.0f, 1e-5f) << "sanity check: both channels audible before solo";
    }

    apply(mixer_.setChannelSolo(channelA, true));
    process();
    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 1.0f, 1e-5f) << "only the soloed channel A should reach master";
    }

    apply(mixer_.setChannelSolo(channelA, false));
    process();
    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 2.0f, 1e-5f) << "un-soloing restores B, since it was never actually muted";
    }
}

TEST_F(MixerTest, SendTapsChannelOutputIntoAnAuxBusWithoutRemovingItFromThePrimaryPath) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    const MixerBusId aux = mixer_.addBus("Aux", 2, master);
    const MixerChannelId channel = mixer_.addChannel("Track 1", 2, master);
    engine_.connect(engine_.addNode(std::make_unique<ConstantSourceNode>(2, 0.5f)), mixer_.channelInput(channel));
    const auto send = mixer_.addSend(channel, aux, /*levelDb=*/0.0f);  // 0dB = unity
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process();
    // Primary path (0.5, unity channel gain) + send path (0.5 tapped at
    // unity, through the aux bus at unity) both reach master: 0.5 + 0.5.
    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 1.0f, 1e-5f);
    }

    apply(mixer_.setSendLevelDb(send, -100.0f));  // effectively off
    process();
    for (std::size_t i = 0; i < kNumFrames; ++i) {
        EXPECT_NEAR(outputL_[i], 0.5f, 1e-4f) << "primary path alone once the send is turned down";
    }
}

}  // namespace
}  // namespace daw::application
