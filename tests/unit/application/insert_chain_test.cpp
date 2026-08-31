#include "application/insert_chain.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "application/graph_engine.hpp"
#include "core/graph/i_audio_graph_node.hpp"
#include "core/graph/nodes/gain_node.hpp"
#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

#ifndef DAW_TEST_ADELAY_MODULE_DIR
#error "DAW_TEST_ADELAY_MODULE_DIR must be defined by CMake"
#endif

namespace {

using daw::application::GraphEngine;
using daw::application::InsertChain;
using daw::core::graph::AudioBlockContext;
using daw::core::graph::IAudioGraphNode;
using daw::core::graph::NodeParameterId;
using daw::core::graph::TransportSnapshot;
using daw::core::graph::nodes::GainNode;
using daw::core::plugin_host::PluginDescriptor;
using daw::infrastructure::plugin_formats::vst3::Vst3PluginHost;

constexpr double kSampleRate = 44100.0;
constexpr std::uint32_t kBlockFrames = 1024;
constexpr std::uint32_t kDelayParamId = 100;
constexpr float kDelaySeconds = 0.01f;

// Fires an impulse at frame 0 on every call (unlike a "once ever" source) so the same graph can be
// rebuilt and re-processed multiple times within one test as InsertChain mutates.
class StereoImpulseSourceNode final : public IAudioGraphNode {
public:
    void process(const AudioBlockContext& context) noexcept override {
        for (float* out : context.outputs) {
            std::fill(out, out + context.numFrames, 0.0f);
        }
        if (context.numFrames > 0) {
            for (float* out : context.outputs) {
                out[0] = 1.0f;
            }
        }
    }
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 2; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}
};

std::filesystem::path adelayBundleDirectory() {
    return std::filesystem::path(DAW_TEST_ADELAY_MODULE_DIR).parent_path().parent_path().parent_path();
}

// Returns the frame index of the first sample whose magnitude exceeds the noise floor, or npos.
std::size_t findImpulseOnset(const std::vector<float>& channel) {
    for (std::size_t i = 0; i < channel.size(); ++i) {
        if (std::abs(channel[i]) > 0.5f) {
            return i;
        }
    }
    return static_cast<std::size_t>(-1);
}

struct GraphFixture {
    GraphEngine engine{kBlockFrames};
    daw::core::graph::NodeId sourceId{};
    daw::core::graph::NodeId masterId{};
    std::unique_ptr<InsertChain> chain;

    GraphFixture() {
        sourceId = engine.addNode(std::make_unique<StereoImpulseSourceNode>());
        masterId = engine.addNode(std::make_unique<GainNode>(2, 1.0f));
        engine.connect(sourceId, masterId);
        engine.setMaster(masterId);
        engine.prepare(kSampleRate);
        chain = std::make_unique<InsertChain>(engine, sourceId, masterId);
    }

    std::size_t processAndFindOnset() {
        std::vector<float> outputL(kBlockFrames, -99.0f);
        std::vector<float> outputR(kBlockFrames, -99.0f);
        std::vector<float*> outputPointers{outputL.data(), outputR.data()};
        engine.processBlock(std::span<float* const>(outputPointers.data(), outputPointers.size()), kBlockFrames,
                             TransportSnapshot{});
        return findImpulseOnset(outputL);
    }
};

PluginDescriptor findAdelayDescriptor(Vst3PluginHost& host) {
    const auto descriptors = host.scan(adelayBundleDirectory());
    const auto it = std::find_if(descriptors.begin(), descriptors.end(),
                                  [](const PluginDescriptor& d) { return d.name == "ADelay"; });
    return it != descriptors.end() ? *it : PluginDescriptor{};
}

}

TEST(InsertChainTest, NoInsertsPassesAudioThroughUnchanged) {
    GraphFixture fixture;
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();
    EXPECT_EQ(fixture.processAndFindOnset(), 0u);
}

TEST(InsertChainTest, AddedPluginDelaysAudioThroughTheGraph) {
    Vst3PluginHost host;
    const PluginDescriptor descriptor = findAdelayDescriptor(host);
    ASSERT_FALSE(descriptor.uniqueId.empty());

    GraphFixture fixture;
    std::string error;
    const auto nodeId = fixture.chain->addPlugin(host, descriptor, kSampleRate, kBlockFrames, error);
    ASSERT_TRUE(nodeId.has_value()) << error;
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();

    fixture.engine.routeParameterCommand(*nodeId, static_cast<NodeParameterId>(kDelayParamId), kDelaySeconds);

    const auto expectedOnset = static_cast<std::size_t>(static_cast<double>(kDelaySeconds) * kSampleRate);
    EXPECT_EQ(fixture.processAndFindOnset(), expectedOnset);
}

TEST(InsertChainTest, BypassedPluginIsExcludedFromTheActiveGraph) {
    Vst3PluginHost host;
    const PluginDescriptor descriptor = findAdelayDescriptor(host);
    ASSERT_FALSE(descriptor.uniqueId.empty());

    GraphFixture fixture;
    std::string error;
    const auto nodeId = fixture.chain->addPlugin(host, descriptor, kSampleRate, kBlockFrames, error);
    ASSERT_TRUE(nodeId.has_value()) << error;
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();
    fixture.engine.routeParameterCommand(*nodeId, static_cast<NodeParameterId>(kDelayParamId), kDelaySeconds);

    ASSERT_TRUE(fixture.chain->setBypassed(*nodeId, true));
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();
    EXPECT_EQ(fixture.processAndFindOnset(), 0u);

    ASSERT_TRUE(fixture.chain->setBypassed(*nodeId, false));
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();
    const auto expectedOnset = static_cast<std::size_t>(static_cast<double>(kDelaySeconds) * kSampleRate);
    EXPECT_EQ(fixture.processAndFindOnset(), expectedOnset);
}

TEST(InsertChainTest, RemovedPluginRestoresDirectConnection) {
    Vst3PluginHost host;
    const PluginDescriptor descriptor = findAdelayDescriptor(host);
    ASSERT_FALSE(descriptor.uniqueId.empty());

    GraphFixture fixture;
    std::string error;
    const auto nodeId = fixture.chain->addPlugin(host, descriptor, kSampleRate, kBlockFrames, error);
    ASSERT_TRUE(nodeId.has_value()) << error;
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();

    ASSERT_TRUE(fixture.chain->removePlugin(*nodeId));
    ASSERT_TRUE(fixture.engine.build()) << fixture.engine.lastErrorMessage();
    EXPECT_EQ(fixture.processAndFindOnset(), 0u);
    EXPECT_TRUE(fixture.chain->inserts().empty());
}

TEST(InsertChainTest, SetParameterValueUpdatesTheGuiSideCacheAndReturnsACommand) {
    Vst3PluginHost host;
    const PluginDescriptor descriptor = findAdelayDescriptor(host);
    ASSERT_FALSE(descriptor.uniqueId.empty());

    GraphFixture fixture;
    std::string error;
    const auto nodeId = fixture.chain->addPlugin(host, descriptor, kSampleRate, kBlockFrames, error);
    ASSERT_TRUE(nodeId.has_value()) << error;
    ASSERT_FALSE(fixture.chain->inserts()[0].parameterValues.empty());

    const auto paramId = fixture.chain->inserts()[0].instance->parameterInfo(0).id;
    const auto command = fixture.chain->setParameterValue(*nodeId, paramId, 0.75f);
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->nodeId, *nodeId);
    EXPECT_FLOAT_EQ(command->value, 0.75f);
    EXPECT_FLOAT_EQ(fixture.chain->inserts()[0].parameterValues[0], 0.75f);
}
