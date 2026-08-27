#include "application/graph_engine.hpp"

#include <cmath>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "core/graph/nodes/gain_node.hpp"
#include "core/graph/nodes/oscillator_source_node.hpp"

namespace daw::application {
namespace {

using daw::core::graph::AudioBlockContext;
using daw::core::graph::IAudioGraphNode;
using daw::core::graph::NodeId;
using daw::core::graph::NodeParameterId;
using daw::core::graph::nodes::GainNode;
using daw::core::graph::nodes::OscillatorSourceNode;

constexpr std::uint32_t kMaxFramesPerBlock = 256;
constexpr std::uint32_t kNumFrames = 128;
constexpr double kSampleRate = 48000.0;

// Mono source that writes a fixed value every block, used to make fan-in
// sums exactly predictable (an oscillator's value at an arbitrary sample
// isn't a convenient thing to assert on).
class ConstantSourceNode final : public IAudioGraphNode {
public:
    explicit ConstantSourceNode(float value) : value_(value) {}
    void process(const AudioBlockContext& context) noexcept override {
        float* out = context.outputs[0];
        for (std::uint32_t i = 0; i < context.numFrames; ++i) {
            out[i] = value_;
        }
    }
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 1; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    float value_;
};

class GraphEngineTest : public ::testing::Test {
protected:
    GraphEngineTest() : engine_(kMaxFramesPerBlock), output_(kNumFrames, -99.0f) {
        engine_.prepare(kSampleRate);
        outputPointers_ = {output_.data()};
    }

    void process(double positionSeconds = 0.0) {
        daw::core::graph::TransportSnapshot transport;
        transport.positionSeconds = positionSeconds;
        engine_.processBlock(std::span<float* const>(outputPointers_.data(), outputPointers_.size()), kNumFrames,
                              transport);
    }

    GraphEngine engine_;
    std::vector<float> output_;
    std::vector<float*> outputPointers_;
};

TEST_F(GraphEngineTest, BuildFailsWithoutAMaster) {
    const NodeId gain = engine_.addNode(std::make_unique<GainNode>(1));
    (void)gain;
    EXPECT_FALSE(engine_.build());
}

TEST_F(GraphEngineTest, BuildFailsOnCycle) {
    const NodeId a = engine_.addNode(std::make_unique<GainNode>(1));
    const NodeId b = engine_.addNode(std::make_unique<GainNode>(1));
    engine_.connect(a, b);
    engine_.connect(b, a);
    engine_.setMaster(a);
    EXPECT_FALSE(engine_.build());
}

TEST_F(GraphEngineTest, BuildFailsOnChannelCountMismatch) {
    const NodeId mono = engine_.addNode(std::make_unique<GainNode>(1));
    const NodeId stereo = engine_.addNode(std::make_unique<GainNode>(2));
    engine_.connect(mono, stereo);
    engine_.setMaster(stereo);
    EXPECT_FALSE(engine_.build());
}

TEST_F(GraphEngineTest, BuildFailsWhenANodeExpectingInputHasNoConnection) {
    const NodeId gain = engine_.addNode(std::make_unique<GainNode>(1));  // needs 1 input, never connected
    engine_.setMaster(gain);
    EXPECT_FALSE(engine_.build());
}

TEST_F(GraphEngineTest, ProcessesAChainInTopologicalOrder) {
    const NodeId osc = engine_.addNode(std::make_unique<OscillatorSourceNode>(440.0f));
    const NodeId gain = engine_.addNode(std::make_unique<GainNode>(1, 0.5f));
    engine_.connect(osc, gain);
    engine_.setMaster(gain);
    ASSERT_TRUE(engine_.build());

    process();

    bool hasNonZero = false;
    for (float sample : output_) {
        EXPECT_LE(std::abs(sample), 0.5f + 1e-4f);  // oscillator peak 1.0 * gain 0.5
        if (sample != 0.0f) hasNonZero = true;
    }
    EXPECT_TRUE(hasNonZero);
}

TEST_F(GraphEngineTest, FanInSumsAllProducersBeforeCallingTheConsumer) {
    const NodeId sourceA = engine_.addNode(std::make_unique<ConstantSourceNode>(0.3f));
    const NodeId sourceB = engine_.addNode(std::make_unique<ConstantSourceNode>(0.4f));
    const NodeId bus = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    engine_.connect(sourceA, bus);
    engine_.connect(sourceB, bus);
    engine_.setMaster(bus);
    ASSERT_TRUE(engine_.build());

    process();

    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.7f, 1e-5f);
    }
}

TEST_F(GraphEngineTest, FanOutDeliversOneProducersOutputToEveryConsumer) {
    // Nothing in connect()/build() ever prevented the same `from` appearing
    // in more than one edge, but no test exercised it until Fase 11's aux
    // sends needed a channel's output to feed both its primary destination
    // and a send at once — see ARCHITECTURE.md Fase 11, decisione 4. Gains
    // are chosen (0.4 + 0.6 = 1.0) so a broken fan-out — where only one of
    // the two consumers actually receives the source, e.g. a second
    // connect() from the same producer silently overwriting the first —
    // would produce 0.2 or 0.3 instead of the correct 0.5, not just fail to
    // build.
    const NodeId source = engine_.addNode(std::make_unique<ConstantSourceNode>(0.5f));
    const NodeId consumerA = engine_.addNode(std::make_unique<GainNode>(1, 0.4f));
    const NodeId consumerB = engine_.addNode(std::make_unique<GainNode>(1, 0.6f));
    const NodeId master = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));

    engine_.connect(source, consumerA);
    engine_.connect(source, consumerB);  // same producer as above: fan-out
    engine_.connect(consumerA, master);
    engine_.connect(consumerB, master);
    engine_.setMaster(master);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process();

    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.5f, 1e-5f);
    }
}

TEST_F(GraphEngineTest, MultipleFanInStepsInTheSameBlockAllProduceCorrectSums) {
    // Regression test for a Phase 3 review finding: mix buffers used to sum
    // a step's producers used to stay checked out from the pool until the
    // *next* fan-in step happened to clear them, instead of being released
    // right after that step's process() call. With only one fan-in step
    // per block this was invisible; a graph with two buses feeding a
    // master (three fan-in steps total) is exactly the shape that would
    // have exhausted the pool budget fastest.
    const NodeId a1 = engine_.addNode(std::make_unique<ConstantSourceNode>(0.1f));
    const NodeId a2 = engine_.addNode(std::make_unique<ConstantSourceNode>(0.1f));
    const NodeId bus1 = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId b1 = engine_.addNode(std::make_unique<ConstantSourceNode>(0.2f));
    const NodeId b2 = engine_.addNode(std::make_unique<ConstantSourceNode>(0.2f));
    const NodeId bus2 = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId master = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));

    engine_.connect(a1, bus1);
    engine_.connect(a2, bus1);
    engine_.connect(b1, bus2);
    engine_.connect(b2, bus2);
    engine_.connect(bus1, master);
    engine_.connect(bus2, master);
    engine_.setMaster(master);
    ASSERT_TRUE(engine_.build());

    process();

    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.6f, 1e-5f);  // (0.1+0.1) + (0.2+0.2)
    }
}

TEST_F(GraphEngineTest, RouteParameterCommandChangesNodeBehaviorOnTheNextBlock) {
    const NodeId source = engine_.addNode(std::make_unique<ConstantSourceNode>(1.0f));
    const NodeId gain = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    engine_.connect(source, gain);
    engine_.setMaster(gain);
    ASSERT_TRUE(engine_.build());

    engine_.routeParameterCommand(gain, GainNode::kGainParameter, 0.25f);
    process();

    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.25f, 1e-5f);
    }
}

TEST_F(GraphEngineTest, RouteParameterCommandWithOutOfRangeNodeIdIsIgnoredNotFatal) {
    const NodeId gain = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId source = engine_.addNode(std::make_unique<ConstantSourceNode>(1.0f));
    engine_.connect(source, gain);
    engine_.setMaster(gain);
    ASSERT_TRUE(engine_.build());

    engine_.routeParameterCommand(static_cast<NodeId>(999), GainNode::kGainParameter, 0.1f);
    process();  // must not crash; gain node is untouched

    for (float sample : output_) {
        EXPECT_NEAR(sample, 1.0f, 1e-5f);
    }
}

TEST_F(GraphEngineTest, ProcessBlockWritesSilenceBeforeAnyGraphIsBuilt) {
    process();
    for (float sample : output_) {
        EXPECT_EQ(sample, 0.0f);
    }
}

TEST_F(GraphEngineTest, ANodeAddedAndConnectedAfterAnEarlierBuildJoinsTheNextSnapshot) {
    const NodeId master = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId sourceA = engine_.addNode(std::make_unique<ConstantSourceNode>(0.3f));
    engine_.connect(sourceA, master);
    engine_.setMaster(master);
    ASSERT_TRUE(engine_.build());
    process();
    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.3f, 1e-5f);
    }

    // Added and wired in *after* the graph was already built once (and, in
    // spirit, already "playing") — exactly what a live "add a clip" edit
    // needs to do.
    const NodeId sourceB = engine_.addNode(std::make_unique<ConstantSourceNode>(0.4f));
    engine_.connect(sourceB, master);
    ASSERT_TRUE(engine_.build());
    process();
    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.7f, 1e-5f);  // fan-in sum now includes the live-added source
    }
}

TEST_F(GraphEngineTest, DisconnectingANodeAndRebuildingRemovesItFromTheNextSnapshotWithoutFreeingIt) {
    const NodeId master = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId keep = engine_.addNode(std::make_unique<ConstantSourceNode>(0.2f));
    const NodeId removed = engine_.addNode(std::make_unique<ConstantSourceNode>(0.5f));
    engine_.connect(keep, master);
    engine_.connect(removed, master);
    engine_.setMaster(master);
    ASSERT_TRUE(engine_.build());
    process();
    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.7f, 1e-5f);
    }

    engine_.disconnect(removed, master);
    ASSERT_TRUE(engine_.build());
    process();
    for (float sample : output_) {
        EXPECT_NEAR(sample, 0.2f, 1e-5f);  // `removed`'s node is still allocated, just no longer reachable
    }
}

TEST_F(GraphEngineTest, AnOrphanedNodeDoesNotCountAgainstTheStepLimit) {
    // Add and immediately orphan enough nodes to exceed kMaxSteps if they
    // were still counted — build() must succeed because none of them have a
    // path to the master (the whole point of reachability-restricted
    // build(), see its own comment). `keep` gives master a real, permanent
    // producer so build() never trips the unrelated "needs input" check.
    const NodeId master = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId keep = engine_.addNode(std::make_unique<ConstantSourceNode>(1.0f));
    engine_.connect(keep, master);
    engine_.setMaster(master);
    for (int i = 0; i < 100; ++i) {
        const NodeId orphan = engine_.addNode(std::make_unique<ConstantSourceNode>(1.0f));
        engine_.connect(orphan, master);
        engine_.disconnect(orphan, master);
    }
    EXPECT_TRUE(engine_.build()) << engine_.lastErrorMessage();
}

TEST_F(GraphEngineTest, AddNodePastCapacityIsRejectedCleanlyNotFatal) {
    // Exhausting the real 65536-node cap in a unit test isn't practical;
    // this instead documents+exercises the out-of-range-id contract every
    // caller relies on when capacity IS exhausted, by manufacturing the
    // same situation addNode() itself falls back to: an id one past the
    // last real node, fed into connect()/routeParameterCommand()/build()
    // exactly as addNode() would return it.
    const NodeId master = engine_.addNode(std::make_unique<GainNode>(1, 1.0f));
    const NodeId source = engine_.addNode(std::make_unique<ConstantSourceNode>(1.0f));
    engine_.connect(source, master);
    engine_.setMaster(master);
    const auto staleId = static_cast<NodeId>(2);  // one past the two real nodes (indices 0, 1)
    engine_.connect(staleId, master);              // silently ignored by build()'s bounds check
    EXPECT_TRUE(engine_.build()) << engine_.lastErrorMessage();
    engine_.routeParameterCommand(staleId, GainNode::kGainParameter, 0.1f);  // must not crash
    process();
    for (float sample : output_) {
        EXPECT_NEAR(sample, 1.0f, 1e-5f);
    }
}

}  // namespace
}  // namespace daw::application
