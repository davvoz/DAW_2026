#include "application/graph_engine.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "core/graph/i_audio_graph_node.hpp"
#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

#ifndef DAW_TEST_ADELAY_MODULE_DIR
#error "DAW_TEST_ADELAY_MODULE_DIR must be defined by CMake"
#endif

// End-to-end proof that a hosted VST3 plug-in works as a real GraphEngine
// node with no wrapper (ARCHITECTURE.md Fase 10, decisione 4:
// IPluginInstance already extends IAudioGraphNode): built into an actual
// graph, addressed by NodeId through the same generic
// GraphEngine::routeParameterCommand() every built-in node uses, and
// walked by GraphEngine::processBlock() exactly like GainNode/ClipPlayerNode.
// This is the first occupant of tests/integration/ (previously an empty
// placeholder directory, see docs/ARCHITECTURE.md folder structure) —
// deliberately a separate CMake target from tests/unit, since it exercises
// a cross-layer path (Application + Infrastructure) rather than one
// component in isolation.

namespace {

using daw::core::graph::AudioBlockContext;
using daw::core::graph::IAudioGraphNode;
using daw::core::graph::NodeParameterId;
using daw::core::graph::TransportSnapshot;

constexpr double kSampleRate = 44100.0;
constexpr std::uint32_t kBlockFrames = 1024;
constexpr std::uint32_t kDelayParamId = 100;  // ADelay's kDelayId

// A stereo source that emits a single full-scale impulse on its very first
// processed frame, then silence forever after — deliberately minimal, just
// enough to prove a signal actually flows source -> plug-in -> master
// through the real graph.
class StereoImpulseSourceNode final : public IAudioGraphNode {
public:
    void process(const AudioBlockContext& context) noexcept override {
        for (float* out : context.outputs) {
            std::fill(out, out + context.numFrames, 0.0f);
        }
        if (!fired_ && context.numFrames > 0) {
            for (float* out : context.outputs) {
                out[0] = 1.0f;
            }
            fired_ = true;
        }
    }
    [[nodiscard]] std::uint32_t numInputChannels() const noexcept override { return 0; }
    [[nodiscard]] std::uint32_t numOutputChannels() const noexcept override { return 2; }
    void setParameterRealtime(NodeParameterId, float) noexcept override {}

private:
    bool fired_{false};
};

std::filesystem::path adelayBundleDirectory() {
    return std::filesystem::path(DAW_TEST_ADELAY_MODULE_DIR).parent_path().parent_path().parent_path();
}

}  // namespace

TEST(Vst3GraphIntegrationTest, HostedPluginProcessesRealAudioThroughARealGraph) {
    daw::infrastructure::plugin_formats::vst3::Vst3PluginHost host;
    const auto descriptors = host.scan(adelayBundleDirectory());
    const auto descriptorIt =
        std::find_if(descriptors.begin(), descriptors.end(),
                     [](const daw::core::plugin_host::PluginDescriptor& d) { return d.name == "ADelay"; });
    ASSERT_NE(descriptorIt, descriptors.end());

    auto pluginNode = host.instantiate(*descriptorIt, kSampleRate, kBlockFrames);
    ASSERT_NE(pluginNode, nullptr) << host.lastErrorMessage();

    daw::application::GraphEngine engine(kBlockFrames);
    const auto sourceId = engine.addNode(std::make_unique<StereoImpulseSourceNode>());
    const auto pluginId = engine.addNode(std::move(pluginNode));
    engine.connect(sourceId, pluginId);
    engine.setMaster(pluginId);
    engine.prepare(kSampleRate);
    ASSERT_TRUE(engine.build()) << engine.lastErrorMessage();

    constexpr float kDelaySeconds = 0.01f;
    engine.routeParameterCommand(pluginId, static_cast<NodeParameterId>(kDelayParamId), kDelaySeconds);

    std::vector<float> outputL(kBlockFrames, -99.0f);
    std::vector<float> outputR(kBlockFrames, -99.0f);
    std::vector<float*> outputPointers{outputL.data(), outputR.data()};
    engine.processBlock(std::span<float* const>(outputPointers.data(), outputPointers.size()), kBlockFrames,
                         TransportSnapshot{});

    // See vst3_plugin_instance_test.cpp's identical assertion for why this
    // widens to double before multiplying instead of computing in float:
    // ADelay computes (int32)(mDelay * sampleRate) in double, and 0.01f is
    // not exactly representable, so the true product truncates to 440, not
    // the 441 a naive float computation would suggest.
    const auto expectedOnset =
        static_cast<std::size_t>(static_cast<double>(kDelaySeconds) * kSampleRate);
    std::size_t onset = 0;
    bool found = false;
    for (std::size_t i = 0; i < outputL.size(); ++i) {
        if (std::abs(outputL[i]) > 0.5f) {
            onset = i;
            found = true;
            break;
        }
    }
    ASSERT_TRUE(found) << "no delayed impulse reached the master output";
    EXPECT_EQ(onset, expectedOnset);
}
