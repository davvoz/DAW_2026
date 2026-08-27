#include "core/graph/nodes/midi_clip_player_node.hpp"

#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "core/looping/loop_region.hpp"
#include "core/midi/midi_clip.hpp"

namespace daw::core::graph::nodes {
namespace {

using daw::core::looping::LoopRegion;
using daw::core::looping::LoopSyncMode;
using daw::core::midi::MidiCcEvent;
using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;

constexpr double kSampleRate = 48000.0;
constexpr std::uint32_t kNumFrames = 512;
constexpr double kTempoBpm = 120.0;

AudioBlockContext makeContext(std::vector<float>& buffer, std::vector<float*>& pointers,
                               const TransportSnapshot& transport) {
    pointers = {buffer.data()};
    AudioBlockContext context;
    context.inputs = {};
    context.outputs = std::span<float* const>(pointers.data(), pointers.size());
    context.numFrames = static_cast<std::uint32_t>(buffer.size());
    context.sampleRate = kSampleRate;
    context.transport = transport;
    return context;
}

TransportSnapshot makeValidTransport(double positionQuarterNotes) {
    TransportSnapshot transport;
    transport.musicalPositionValid = true;
    transport.tempoValid = true;
    transport.tempoBpm = kTempoBpm;
    transport.positionQuarterNotes = positionQuarterNotes;
    return transport;
}

// Reference sine+AR-envelope formula independently re-derived from
// dsp/midi/simple_synth_voice.hpp's documented spec — same discipline as
// simple_synth_voice_test.cpp and the Fase 10 VST3 float-widening test:
// this exercises the shape of the computation, not just "non-silence".
std::vector<float> expectedSignal(float frequencyHz, float velocityGain, std::size_t numSamples) {
    constexpr float kAttackSeconds = 0.005f;
    std::vector<float> out(numSamples, 0.0f);
    double phase = 0.0;
    float envelope = 0.0f;
    const double phaseIncrement = 2.0 * std::numbers::pi * static_cast<double>(frequencyHz) / kSampleRate;
    const float attackStep = 1.0f / (kAttackSeconds * static_cast<float>(kSampleRate));
    for (std::size_t i = 0; i < numSamples; ++i) {
        envelope = std::min(envelope + attackStep, 1.0f);
        out[i] = velocityGain * envelope * static_cast<float>(std::sin(phase));
        phase += phaseIncrement;
        if (phase >= 2.0 * std::numbers::pi) {
            phase -= 2.0 * std::numbers::pi;
        }
    }
    return out;
}

TEST(MidiClipPlayerNodeTest, ReportsNoInputsOneMonoOutput) {
    auto clip = std::make_shared<MidiClip>();
    MidiClipPlayerNode node(clip);
    EXPECT_EQ(node.numInputChannels(), 0u);
    EXPECT_EQ(node.numOutputChannels(), 1u);
}

TEST(MidiClipPlayerNodeTest, NoteOnsetIsSampleAccurateWithinTheBlock) {
    constexpr std::uint32_t kOffset = 100;
    const double beatsPerSample = (kTempoBpm / 60.0) / kSampleRate;

    auto clip = std::make_shared<MidiClip>();
    clip->notes.push_back(MidiNoteEvent{.pitch = 69,
                                         .velocity = 127,
                                         .channel = 0,
                                         .startBeat = kOffset * beatsPerSample,
                                         .durationBeats = 10.0});

    MidiClipPlayerNode node(clip);

    std::vector<float> out(kNumFrames, -99.0f);
    std::vector<float*> pointers;
    AudioBlockContext context = makeContext(out, pointers, makeValidTransport(0.0));
    node.process(context);

    for (std::uint32_t i = 0; i < kOffset; ++i) {
        ASSERT_EQ(out[i], 0.0f) << "sample " << i;
    }
    // Pitch 69 (A4) = 440Hz; velocity 127 -> velocityGain 1.0.
    const std::vector<float> expected = expectedSignal(440.0f, 1.0f, kNumFrames - kOffset);
    for (std::uint32_t i = kOffset; i < kNumFrames; ++i) {
        ASSERT_NEAR(out[i], expected[i - kOffset], 1e-4f) << "sample " << i;
    }
}

TEST(MidiClipPlayerNodeTest, NoteOffIsScheduledAndTheVoiceEventuallyGoesSilent) {
    const double beatsPerSample = (kTempoBpm / 60.0) / kSampleRate;
    auto clip = std::make_shared<MidiClip>();
    clip->notes.push_back(MidiNoteEvent{
        .pitch = 69, .velocity = 127, .channel = 0, .startBeat = 0.0, .durationBeats = 200 * beatsPerSample});

    MidiClipPlayerNode node(clip);

    // Attack (~240 samples) + duration (200 samples, elapsed within block 0)
    // + release (~2400 samples at 48kHz) fits comfortably within 10 blocks
    // of 512 frames (5120 samples).
    constexpr int kNumBlocks = 10;
    std::vector<float> lastBlock;
    for (int b = 0; b < kNumBlocks; ++b) {
        std::vector<float> out(kNumFrames, -99.0f);
        std::vector<float*> pointers;
        AudioBlockContext context = makeContext(out, pointers, makeValidTransport(b * kNumFrames * beatsPerSample));
        node.process(context);
        lastBlock = out;
    }
    for (float sample : lastBlock) {
        EXPECT_EQ(sample, 0.0f);
    }
}

TEST(MidiClipPlayerNodeTest, LoopEnabledKeepsTheClipAudibleFarBeyondItsOriginalNotes) {
    const double beatsPerSample = (kTempoBpm / 60.0) / kSampleRate;
    const auto makeClip = [&](bool loop) {
        auto clip = std::make_shared<MidiClip>();
        clip->notes.push_back(MidiNoteEvent{
            .pitch = 69, .velocity = 127, .channel = 0, .startBeat = 0.0, .durationBeats = 50 * beatsPerSample});
        clip->loopEnabled = loop;
        clip->loopRegion = LoopRegion{.startPosition = 0.0, .endPosition = 300 * beatsPerSample, .mode = LoopSyncMode::BeatSync};
        return clip;
    };

    const auto renderLastBlock = [&](bool loop) {
        MidiClipPlayerNode node(makeClip(loop));
        constexpr int kNumBlocks = 20;
        std::vector<float> lastBlock;
        for (int b = 0; b < kNumBlocks; ++b) {
            std::vector<float> out(kNumFrames, -99.0f);
            std::vector<float*> pointers;
            AudioBlockContext context =
                makeContext(out, pointers, makeValidTransport(b * kNumFrames * beatsPerSample));
            node.process(context);
            lastBlock = out;
        }
        return lastBlock;
    };

    for (float sample : renderLastBlock(false)) {
        EXPECT_EQ(sample, 0.0f);
    }

    bool hasNonZero = false;
    for (float sample : renderLastBlock(true)) {
        if (sample != 0.0f) {
            hasNonZero = true;
            break;
        }
    }
    EXPECT_TRUE(hasNonZero) << "looping should keep re-triggering the note far past its single original occurrence";
}

TEST(MidiClipPlayerNodeTest, LengthBeatsPreventsANoteAtOrAfterItFromEverTriggering) {
    const double beatsPerSample = (kTempoBpm / 60.0) / kSampleRate;
    const auto makeClip = [&](bool setLength) {
        auto clip = std::make_shared<MidiClip>();
        clip->notes.push_back(MidiNoteEvent{
            .pitch = 69, .velocity = 127, .channel = 0, .startBeat = 100 * beatsPerSample, .durationBeats = 50 * beatsPerSample});
        if (setLength) {
            clip->lengthBeats = 100 * beatsPerSample;  // note starts exactly at the cutoff
        }
        return clip;
    };

    const auto renderIsEverAudible = [&](bool setLength) {
        MidiClipPlayerNode node(makeClip(setLength));
        constexpr int kNumBlocks = 5;
        for (int b = 0; b < kNumBlocks; ++b) {
            std::vector<float> out(kNumFrames, -99.0f);
            std::vector<float*> pointers;
            AudioBlockContext context = makeContext(out, pointers, makeValidTransport(b * kNumFrames * beatsPerSample));
            node.process(context);
            for (float sample : out) {
                if (sample != 0.0f) {
                    return true;
                }
            }
        }
        return false;
    };

    EXPECT_FALSE(renderIsEverAudible(true)) << "a note starting at/after clip.lengthBeats must never trigger";
    EXPECT_TRUE(renderIsEverAudible(false)) << "sanity check: the same note plays normally without lengthBeats set";
}

TEST(MidiClipPlayerNodeTest, FreeRunningFallbackAdvancesAcrossBlocksWhenTransportIsInvalid) {
    constexpr std::uint32_t kBlockFrames = 256;
    constexpr double kFallbackTempoBpm = 120.0;
    const double beatsPerSample = (kFallbackTempoBpm / 60.0) / kSampleRate;
    constexpr std::uint32_t kAbsoluteOnsetSample = 562;  // falls in block index 2, offset 50

    auto clip = std::make_shared<MidiClip>();
    clip->notes.push_back(MidiNoteEvent{.pitch = 69,
                                         .velocity = 127,
                                         .channel = 0,
                                         .startBeat = kAbsoluteOnsetSample * beatsPerSample,
                                         .durationBeats = 10.0});

    MidiClipPlayerNode node(clip, kFallbackTempoBpm);

    std::vector<float> lastOut;
    for (int b = 0; b < 3; ++b) {
        std::vector<float> out(kBlockFrames, -99.0f);
        std::vector<float*> pointers;
        AudioBlockContext context = makeContext(out, pointers, TransportSnapshot{});
        node.process(context);
        lastOut = out;
    }

    constexpr std::uint32_t kExpectedOffset = kAbsoluteOnsetSample - 2 * kBlockFrames;  // 562 - 512 = 50
    for (std::uint32_t i = 0; i < kExpectedOffset; ++i) {
        ASSERT_EQ(lastOut[i], 0.0f) << "sample " << i;
    }
    const std::vector<float> expected = expectedSignal(440.0f, 1.0f, kBlockFrames - kExpectedOffset);
    for (std::uint32_t i = kExpectedOffset; i < kBlockFrames; ++i) {
        ASSERT_NEAR(lastOut[i], expected[i - kExpectedOffset], 1e-4f) << "sample " << i;
    }
}

TEST(MidiClipPlayerNodeTest, Cc7AppliesAsABlockGranularityGainMultiplier) {
    const double beatsPerSample = (kTempoBpm / 60.0) / kSampleRate;
    const auto makeClip = [&](bool withCc) {
        auto clip = std::make_shared<MidiClip>();
        clip->notes.push_back(
            MidiNoteEvent{.pitch = 69, .velocity = 127, .channel = 0, .startBeat = 0.0, .durationBeats = 10.0});
        if (withCc) {
            clip->ccEvents.push_back(MidiCcEvent{.controller = 7, .value = 64, .channel = 0, .beat = 0.0});
        }
        return clip;
    };

    const auto renderTwoBlocks = [&](bool withCc) {
        MidiClipPlayerNode node(makeClip(withCc));
        std::vector<float> combined;
        for (int b = 0; b < 2; ++b) {
            std::vector<float> out(kNumFrames, 0.0f);
            std::vector<float*> pointers;
            AudioBlockContext context =
                makeContext(out, pointers, makeValidTransport(b * kNumFrames * beatsPerSample));
            node.process(context);
            combined.insert(combined.end(), out.begin(), out.end());
        }
        return combined;
    };

    const std::vector<float> baseline = renderTwoBlocks(false);
    const std::vector<float> attenuated = renderTwoBlocks(true);
    ASSERT_EQ(baseline.size(), attenuated.size());

    constexpr float kExpectedGain = 64.0f / 127.0f;
    for (std::size_t i = 0; i < baseline.size(); ++i) {
        ASSERT_NEAR(attenuated[i], baseline[i] * kExpectedGain, 1e-4f) << "sample " << i;
    }
}

}  // namespace
}  // namespace daw::core::graph::nodes
