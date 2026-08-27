#include "application/audio_engine.hpp"

#include <algorithm>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/graph/i_audio_graph_node.hpp"
#include "core/graph/nodes/clip_player_node.hpp"
#include "core/graph/nodes/gain_node.hpp"
#include "core/graph/nodes/midi_clip_player_node.hpp"
#include "core/graph/nodes/oscillator_source_node.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/tempo/time_signature_map.hpp"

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

TEST_F(AudioEngineTest, PlayheadAdvancesWhilePlayingAndStopResetsItToZero) {
    // playheadFrames is derived from a real core::transport::Transport
    // (post-Fase 14, "motore unico" — see ARCHITECTURE.md): StopCommand now
    // drives Transport::stop(), whose own already-approved contract (Fase
    // 8, decisione 15) is to reset the playhead to 0 — the ordinary DAW
    // convention (Ableton/Reaper: Stop returns to the start; only Pause
    // freezes in place) — not merely to freeze it, which was an artifact of
    // AudioEngine's pre-Transport walking-skeleton playhead counter.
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
    EXPECT_EQ(stateAfterStop->playheadFrames, 0u);  // Transport::stop() resets position, not merely freezes it
    EXPECT_FALSE(stateAfterStop->isPlaying);
}

TEST_F(AudioEngineTest, SeekCommandJumpsThePlayheadEvenWhileStopped) {
    ASSERT_TRUE(engine_.postCommand(SeekCommand{1.5}));
    process();  // still stopped: seek must not start playback on its own

    const auto state = engine_.latestState();
    ASSERT_TRUE(state.has_value());
    EXPECT_FALSE(state->isPlaying);
    EXPECT_EQ(state->playheadFrames, static_cast<std::uint64_t>(1.5 * kSampleRate));
}

TEST_F(AudioEngineTest, SeekCommandRepositionsPlaybackFromTheNewPosition) {
    ASSERT_TRUE(engine_.postCommand(SeekCommand{2.0}));
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();

    const auto state = engine_.latestState();
    ASSERT_TRUE(state.has_value());
    EXPECT_TRUE(state->isPlaying);
    EXPECT_EQ(state->playheadFrames, static_cast<std::uint64_t>(2.0 * kSampleRate) + kNumFrames);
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

// Loop commands (SetLoopEnabledCommand/SetLoopRegionCommand) drive
// core::transport::Transport's own loop wrapping, already fully implemented
// since Fase 8 (Transport::advance()) but never previously reachable from
// outside a test — nothing posted these through AudioEngine's command
// queue until the Arrangement view's loop-strip UI needed to. Block
// size/sample rate chosen so a two-block advance overshoots a short loop
// region by an exact, easily-asserted amount.
TEST_F(AudioEngineTest, LoopRegionWrapsThePlayheadOnceEnabled) {
    // kNumFrames/kSampleRate == 256/48000 ~= 5.333ms/block; a loop region
    // shorter than one block's worth of travel guarantees the second
    // process() call below crosses the loop end and wraps.
    ASSERT_TRUE(engine_.postCommand(SetLoopRegionCommand{0.0, 0.001}));
    ASSERT_TRUE(engine_.postCommand(SetLoopEnabledCommand{true}));
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    process();

    const auto state = engine_.latestState();
    ASSERT_TRUE(state.has_value());
    // Without looping this would be 2 * kNumFrames (512); wrapping back
    // into a ~48-frame-long region makes the exact value depend on
    // fmod-wrap arithmetic, so this only asserts it's nowhere near the
    // unwrapped value rather than duplicating LoopCursor::wrap's own math.
    EXPECT_LT(state->playheadFrames, 2 * kNumFrames);
}

TEST_F(AudioEngineTest, LoopRegionHasNoEffectUntilEnabled) {
    ASSERT_TRUE(engine_.postCommand(SetLoopRegionCommand{0.0, 0.001}));
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    process();

    const auto state = engine_.latestState();
    ASSERT_TRUE(state.has_value());
    EXPECT_EQ(state->playheadFrames, 2 * kNumFrames);  // no wrap: loop never enabled
}

TEST_F(AudioEngineTest, LatestStateReturnsNulloptWhenNothingNewWasPublished) {
    ASSERT_TRUE(engine_.postCommand(PlayCommand{}));
    process();
    ASSERT_TRUE(engine_.latestState().has_value());
    EXPECT_FALSE(engine_.latestState().has_value());  // already drained
}

// Not part of AudioEngineTest's fixture (which builds a fixed
// Oscillator->Gain graph in its constructor): this is the decisive test for
// the whole point of wiring a real Transport into AudioEngine (post-Fase
// 14, "motore unico" — see ARCHITECTURE.md). Before this change, every
// GraphEngine driven by AudioEngine always saw a TransportSnapshot frozen
// at positionSeconds == 0, so a ClipPlayerNode (or any other node reading
// the transport for real) could never work correctly through AudioEngine —
// which is exactly why every GUI playback controller had built its own
// private GraphEngine + manual playhead instead. A ClipPlayerNode wired
// directly into AudioEngine's own graph, with round block-size/sample-rate
// numbers chosen so block boundaries land exactly on the clip's own start,
// must now see its own project-time playback position advance for real.
TEST(AudioEngineTransportIntegrationTest, ClipPlayerNodeSeesARealAdvancingTransportPositionThroughAudioEngine) {
    constexpr std::uint32_t kBlockFrames = 100;
    constexpr double kRate = 1000.0;  // 100 frames/block == exactly 0.1s/block
    constexpr float kClipLevel = 0.42f;

    AudioEngine engine(kBlockFrames);

    auto buffer = std::make_shared<daw::core::clip::AudioSampleBuffer>();
    buffer->sampleRate = kRate;
    buffer->channels.assign(1, std::vector<float>(static_cast<std::size_t>(0.5 * kRate), kClipLevel));  // 0.5s

    // Starts at project second 0.2 — exactly the third block's own start,
    // so which block first goes audible is unambiguous, not a rounding
    // question.
    auto clipNode =
        std::make_unique<daw::core::graph::nodes::ClipPlayerNode>(buffer, /*clipStartPositionSeconds=*/0.2, false);
    const auto clipId = engine.graph().addNode(std::move(clipNode));
    engine.graph().setMaster(clipId);
    ASSERT_TRUE(engine.graph().build());
    engine.prepare(kRate);

    std::vector<float> output(kBlockFrames, -99.0f);
    std::vector<float*> pointers{output.data()};
    const auto process = [&]() {
        engine.onAudioBlock(std::span<float* const>(pointers.data(), pointers.size()), kBlockFrames);
    };
    const auto blockIsSilent = [&] { return std::all_of(output.begin(), output.end(), [](float v) { return v == 0.0f; }); };
    const auto blockIsAtClipLevel = [&] {
        return std::all_of(output.begin(), output.end(), [](float v) { return v == kClipLevel; });
    };

    ASSERT_TRUE(engine.postCommand(PlayCommand{}));
    process();  // block 1: project time [0.0, 0.1) — before the clip's own start (0.2s)
    EXPECT_TRUE(blockIsSilent());
    process();  // block 2: project time [0.1, 0.2) — still before the clip's own start
    EXPECT_TRUE(blockIsSilent());
    process();  // block 3: project time [0.2, 0.3) — the clip's own start; fully inside it
    EXPECT_TRUE(blockIsAtClipLevel());
}

// Companion to the ClipPlayerNode integration test above, for MidiClipPlayerNode
// (post-Fase 14, "Arrangement view unificata"): before AudioEngine populated a
// real musicalPositionValid/tempoValid TransportSnapshot, this node always fell
// back to its own free-running sample counter (see its own class comment),
// completely disconnected from the real project transport — clip.startPositionBeats
// was honored only in that free-running node's own local arithmetic, never
// against the shared project timeline. Block size/sample rate chosen so block
// boundaries land exactly on the clip's own start (0.4 beats == 0.2s at the
// default 120 BPM TempoMap AudioEngine constructs itself with).
TEST(AudioEngineTransportIntegrationTest, MidiClipPlayerNodeSeesARealAdvancingMusicalPositionThroughAudioEngine) {
    constexpr std::uint32_t kBlockFrames = 4800;
    constexpr double kRate = 48000.0;  // 4800 frames/block == exactly 0.1s/block

    AudioEngine engine(kBlockFrames);

    auto clip = std::make_shared<daw::core::midi::MidiClip>();
    clip->startPositionBeats = 0.4;  // 0.2s at 120 BPM — the third block's own start
    daw::core::midi::MidiNoteEvent note;
    note.startBeat = 0.0;
    note.durationBeats = 100.0;
    note.pitch = 69;
    note.velocity = 127;
    clip->notes.push_back(note);

    const auto midiId = engine.graph().addNode(std::make_unique<daw::core::graph::nodes::MidiClipPlayerNode>(clip));
    engine.graph().setMaster(midiId);
    ASSERT_TRUE(engine.graph().build());
    engine.prepare(kRate);

    std::vector<float> output(kBlockFrames, -99.0f);
    std::vector<float*> pointers{output.data()};
    const auto process = [&]() {
        engine.onAudioBlock(std::span<float* const>(pointers.data(), pointers.size()), kBlockFrames);
    };
    const auto blockIsSilent = [&] { return std::all_of(output.begin(), output.end(), [](float v) { return v == 0.0f; }); };

    ASSERT_TRUE(engine.postCommand(PlayCommand{}));
    process();  // block 1: project time [0.0, 0.1) — before the clip's own start (0.2s)
    EXPECT_TRUE(blockIsSilent());
    process();  // block 2: project time [0.1, 0.2) — still before the clip's own start
    EXPECT_TRUE(blockIsSilent());
    process();  // block 3: project time [0.2, 0.3) — the clip's own start; the note triggers
    EXPECT_FALSE(blockIsSilent());
}

// Spy node that only records the TransportSnapshot it was given — timeSig*
// has no audible effect on any built-in node today (see ARCHITECTURE.md),
// so this is the only way to assert it actually reached a node instead of
// staying stuck at AudioEngine::timeSignatureMap()'s own default.
class TransportSpyNode final : public daw::core::graph::IAudioGraphNode {
public:
    void process(const daw::core::graph::AudioBlockContext& context) noexcept override {
        lastTransport = context.transport;
        std::fill(context.outputs[0], context.outputs[0] + context.numFrames, 0.0f);
    }
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 1; }
    void setParameterRealtime(daw::core::graph::NodeParameterId, float) noexcept override {}

    daw::core::graph::TransportSnapshot lastTransport;
};

TEST(AudioEngineTransportIntegrationTest, TimeSignatureMapReachesTheTransportSnapshotEveryBlock) {
    AudioEngine engine(kNumFrames);
    engine.timeSignatureMap().movePoint(0, daw::core::tempo::TimeSignaturePoint{0, 3, 4});

    auto spy = std::make_unique<TransportSpyNode>();
    TransportSpyNode* spyPtr = spy.get();
    const auto spyId = engine.graph().addNode(std::move(spy));
    engine.graph().setMaster(spyId);
    ASSERT_TRUE(engine.graph().build());
    engine.prepare(kSampleRate);

    std::vector<float> output(kNumFrames, -99.0f);
    std::vector<float*> pointers{output.data()};
    ASSERT_TRUE(engine.postCommand(PlayCommand{}));
    engine.onAudioBlock(std::span<float* const>(pointers.data(), pointers.size()), kNumFrames);

    EXPECT_TRUE(spyPtr->lastTransport.timeSigValid);
    EXPECT_EQ(spyPtr->lastTransport.timeSigNumerator, 3u);
    EXPECT_EQ(spyPtr->lastTransport.timeSigDenominator, 4u);
}

}  // namespace
}  // namespace daw::application
