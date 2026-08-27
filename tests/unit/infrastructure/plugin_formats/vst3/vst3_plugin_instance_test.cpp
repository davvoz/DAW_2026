#include "infrastructure/plugin_formats/vst3/vst3_plugin_instance.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "core/graph/i_audio_graph_node.hpp"
#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

#ifndef DAW_TEST_ADELAY_MODULE_DIR
#error "DAW_TEST_ADELAY_MODULE_DIR must be defined by CMake"
#endif

namespace daw::infrastructure::plugin_formats::vst3 {
namespace {

using daw::core::graph::AudioBlockContext;
using daw::core::graph::NodeParameterId;
using daw::core::plugin_host::PluginDescriptor;

constexpr double kSampleRate = 44100.0;
constexpr std::uint32_t kBlockFrames = 1024;

// ADelay's own parameter tags (public.sdk/samples/vst/adelay/source/adelayids.h):
// kDelayId = 100 (seconds, actually applied in process()), kBypassId = 101
// (read but never wired into process() by the sample itself — not usable
// as an "automation reaches the DSP" proof, unlike kDelayId).
constexpr std::uint32_t kDelayParamId = 100;

std::filesystem::path adelayBundleDirectory() {
    return std::filesystem::path(DAW_TEST_ADELAY_MODULE_DIR).parent_path().parent_path().parent_path();
}

std::unique_ptr<daw::core::plugin_host::IPluginInstance> instantiateAdelay(Vst3PluginHost& host) {
    const auto descriptors = host.scan(adelayBundleDirectory());
    const auto it = std::find_if(descriptors.begin(), descriptors.end(),
                                  [](const PluginDescriptor& d) { return d.name == "ADelay"; });
    if (it == descriptors.end()) return nullptr;
    return host.instantiate(*it, kSampleRate, kBlockFrames);
}

struct StereoBlock {
    std::vector<float> inputL;
    std::vector<float> inputR;
    std::vector<float> outputL;
    std::vector<float> outputR;
    std::vector<const float*> inputPointers;
    std::vector<float*> outputPointers;

    explicit StereoBlock(std::uint32_t numFrames)
        : inputL(numFrames, 0.0f), inputR(numFrames, 0.0f), outputL(numFrames, -99.0f), outputR(numFrames, -99.0f) {
        inputPointers = {inputL.data(), inputR.data()};
        outputPointers = {outputL.data(), outputR.data()};
    }

    AudioBlockContext context(double sampleRate) {
        AudioBlockContext context;
        context.inputs = std::span<const float* const>(inputPointers.data(), inputPointers.size());
        context.outputs = std::span<float* const>(outputPointers.data(), outputPointers.size());
        context.numFrames = static_cast<std::uint32_t>(inputL.size());
        context.sampleRate = sampleRate;
        return context;
    }
};

TEST(Vst3PluginInstanceTest, ProcessProducesFiniteCorrectlySizedOutput) {
    Vst3PluginHost host;
    auto instance = instantiateAdelay(host);
    ASSERT_NE(instance, nullptr) << host.lastErrorMessage();

    StereoBlock block(kBlockFrames);
    block.inputL[0] = 1.0f;
    block.inputR[0] = 1.0f;
    instance->process(block.context(kSampleRate));

    for (float sample : block.outputL) {
        ASSERT_TRUE(std::isfinite(sample));
    }
    EXPECT_EQ(block.outputL.size(), kBlockFrames);
}

// The decisive test: proves a parameter set via setParameterRealtime()
// actually reaches the plug-in's DSP through the VST3 inputParameterChanges
// queue — not just sitting inert in this adapter's own pending-value cache.
// A delay line gives an exact, sample-accurate assertion (unlike a vaguer
// "louder/quieter" check): with delay=10ms at 44100Hz, an impulse at frame
// 0 must reappear at exactly frame 441, nowhere else — see ARCHITECTURE.md
// Fase 10 Design Review for why this replaced a gain on/off test (ADelay's
// own bypass parameter is read but never wired into its process(), so it
// wouldn't prove anything).
TEST(Vst3PluginInstanceTest, DelayParameterMovesTheImpulseToTheExactExpectedSample) {
    Vst3PluginHost host;
    auto instance = instantiateAdelay(host);
    ASSERT_NE(instance, nullptr) << host.lastErrorMessage();

    constexpr float kDelaySeconds = 0.01f;
    instance->setParameterRealtime(static_cast<NodeParameterId>(kDelayParamId), kDelaySeconds);

    StereoBlock block(kBlockFrames);
    block.inputL[0] = 1.0f;
    block.inputR[0] = 1.0f;
    instance->process(block.context(kSampleRate));

    // ADelay computes (int32)(mDelay * sampleRate) in double, where mDelay
    // is our float32 kDelaySeconds widened to double by the VST3 parameter
    // queue (ParamValue is double) — 0.01f is not exactly representable,
    // so the true product is a hair under 441.0 and truncates to 440, not
    // the 441 a naive "0.01 * 44100" mental calculation would suggest.
    // Matching that exact widening + truncation here, not rounding, is
    // what makes this an exact test instead of an approximate one.
    const auto expectedOnset =
        static_cast<std::size_t>(static_cast<double>(kDelaySeconds) * kSampleRate);
    std::size_t onset = 0;
    bool found = false;
    for (std::size_t i = 0; i < block.outputL.size(); ++i) {
        if (std::abs(block.outputL[i]) > 0.5f) {
            onset = i;
            found = true;
            break;
        }
    }
    ASSERT_TRUE(found) << "no delayed impulse found anywhere in the output block";
    EXPECT_EQ(onset, expectedOnset);
}

TEST(Vst3PluginInstanceTest, GetParameterRealtimeRoundTripsTheValueJustSet) {
    Vst3PluginHost host;
    auto instance = instantiateAdelay(host);
    ASSERT_NE(instance, nullptr) << host.lastErrorMessage();

    const auto id = static_cast<NodeParameterId>(kDelayParamId);
    instance->setParameterRealtime(id, 0.25f);
    EXPECT_FLOAT_EQ(instance->getParameterRealtime(static_cast<daw::core::plugin_host::ParameterId>(id)), 0.25f);
}

TEST(Vst3PluginInstanceTest, SequentialProcessCallsAtVaryingBlockSizesDoNotDegrade) {
    Vst3PluginHost host;
    auto instance = instantiateAdelay(host);
    ASSERT_NE(instance, nullptr) << host.lastErrorMessage();

    for (std::uint32_t frames : {64u, 512u, 128u, kBlockFrames, 1u}) {
        StereoBlock block(frames);
        instance->process(block.context(kSampleRate));
        for (float sample : block.outputL) {
            ASSERT_TRUE(std::isfinite(sample)) << "block size " << frames;
        }
    }
}

}  // namespace
}  // namespace daw::infrastructure::plugin_formats::vst3
