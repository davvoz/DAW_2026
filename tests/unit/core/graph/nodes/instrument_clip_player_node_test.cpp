#include "core/graph/nodes/instrument_clip_player_node.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "core/midi/midi_clip.hpp"
#include "infrastructure/plugin_formats/vst3/vst3_plugin_host.hpp"

#ifndef DAW_TEST_MDA_VST3_MODULE_DIR
#error "DAW_TEST_MDA_VST3_MODULE_DIR must be defined by CMake"
#endif

namespace daw::core::graph::nodes {
namespace {

using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;
using daw::core::plugin_host::PluginDescriptor;
using daw::infrastructure::plugin_formats::vst3::Vst3PluginHost;

constexpr double kSampleRate = 44100.0;
constexpr std::uint32_t kBlockFrames = 1024;
constexpr double kTempoBpm = 120.0;

std::filesystem::path mdaVst3BundleDirectory() {
    return std::filesystem::path(DAW_TEST_MDA_VST3_MODULE_DIR).parent_path().parent_path().parent_path();
}

// "mda DX10" (public.sdk/samples/vst/mda-vst3) is a real FM synth registered with 0 audio-input
// buses and PlugType::kInstrumentSynth -- a genuine instrument, not one of this SDK's atypical
// note-expression test examples, and it consumes standard NoteOn/NoteOff events via
// ProcessData::inputEvents like any conventional VST3 instrument host would feed it.
std::unique_ptr<daw::core::plugin_host::IPluginInstance> instantiateDx10(Vst3PluginHost& host, std::string& error) {
    const auto descriptors = host.scan(mdaVst3BundleDirectory());
    const auto it = std::find_if(descriptors.begin(), descriptors.end(),
                                  [](const PluginDescriptor& d) { return d.name == "mda DX10"; });
    if (it == descriptors.end()) {
        error = "mda DX10 not found among scanned descriptors";
        return nullptr;
    }
    auto instance = host.instantiate(*it, kSampleRate, kBlockFrames);
    if (!instance) {
        error = host.lastErrorMessage();
    }
    return instance;
}

std::shared_ptr<MidiClip> makeSingleNoteClip(std::uint8_t pitch, double durationBeats) {
    auto clip = std::make_shared<MidiClip>();
    clip->notes.push_back(MidiNoteEvent{pitch, 100, 0, 0.0, durationBeats});
    return clip;
}

TransportSnapshot makeValidTransport(double positionQuarterNotes) {
    TransportSnapshot transport;
    transport.musicalPositionValid = true;
    transport.tempoValid = true;
    transport.tempoBpm = kTempoBpm;
    transport.positionQuarterNotes = positionQuarterNotes;
    return transport;
}

bool hasNonSilentSample(const std::vector<float>& buffer) {
    return std::any_of(buffer.begin(), buffer.end(), [](float sample) { return std::abs(sample) > 1e-4f; });
}

}

TEST(InstrumentClipPlayerNodeTest, WrappedInstrumentNegotiatesZeroAudioInputBuses) {
    Vst3PluginHost host;
    std::string error;
    auto instrument = instantiateDx10(host, error);
    ASSERT_NE(instrument, nullptr) << error;
    EXPECT_EQ(instrument->numInputChannels(), 0u);
    EXPECT_GT(instrument->numOutputChannels(), 0u);
}

TEST(InstrumentClipPlayerNodeTest, ReportsNoInputsOneMonoOutput) {
    Vst3PluginHost host;
    std::string error;
    auto instrument = instantiateDx10(host, error);
    ASSERT_NE(instrument, nullptr) << error;

    InstrumentClipPlayerNode node(makeSingleNoteClip(60, 2.0), std::move(instrument), kBlockFrames);
    EXPECT_EQ(node.numInputChannels(), 0u);
    EXPECT_EQ(node.numOutputChannels(), 1u);
}

TEST(InstrumentClipPlayerNodeTest, NoteOnProducesAudibleSoundWithinAFewBlocks) {
    Vst3PluginHost host;
    std::string error;
    auto instrument = instantiateDx10(host, error);
    ASSERT_NE(instrument, nullptr) << error;

    InstrumentClipPlayerNode node(makeSingleNoteClip(60, 2.0), std::move(instrument), kBlockFrames);

    std::vector<float> outBuffer(kBlockFrames, 0.0f);
    std::vector<float*> outPointers{outBuffer.data()};

    // A block that never triggers the note (transport parked well before the clip) must stay
    // silent -- the negative control for the positive assertion below.
    {
        AudioBlockContext context;
        context.outputs = std::span<float* const>(outPointers.data(), outPointers.size());
        context.numFrames = kBlockFrames;
        context.sampleRate = kSampleRate;
        context.transport = makeValidTransport(-100.0);
        node.process(context);
        EXPECT_FALSE(hasNonSilentSample(outBuffer));
    }

    // Advance through several blocks starting at beat 0 (where the note fires) to give the
    // synth's envelope/FM algorithm time to ramp up, and confirm real audio comes out.
    bool foundSound = false;
    double positionQuarterNotes = 0.0;
    const double beatsPerBlock = (kTempoBpm / 60.0) * (static_cast<double>(kBlockFrames) / kSampleRate);
    for (int block = 0; block < 8 && !foundSound; ++block) {
        std::fill(outBuffer.begin(), outBuffer.end(), 0.0f);
        AudioBlockContext context;
        context.outputs = std::span<float* const>(outPointers.data(), outPointers.size());
        context.numFrames = kBlockFrames;
        context.sampleRate = kSampleRate;
        context.transport = makeValidTransport(positionQuarterNotes);
        node.process(context);
        foundSound = hasNonSilentSample(outBuffer);
        positionQuarterNotes += beatsPerBlock;
    }
    EXPECT_TRUE(foundSound) << "no audible output from the hosted instrument after the note-on";
}

}
