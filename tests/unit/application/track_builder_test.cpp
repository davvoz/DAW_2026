#include "application/track_builder.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include "application/graph_engine.hpp"
#include "application/mixer.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/project/track.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"

namespace daw::application {
namespace {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::TransportSnapshot;
using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;
using daw::core::project::Track;
using daw::core::project::TrackKind;
using daw::core::routing::MixerBusId;
using daw::dsp::timestretch::SignalsmithTimeStretch;

constexpr std::uint32_t kMaxFramesPerBlock = 256;
constexpr std::uint32_t kNumFrames = 32;
constexpr double kSampleRate = 48000.0;

std::shared_ptr<AudioSampleBuffer> makeConstantBuffer(float value, double durationSeconds) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    const auto numFrames = static_cast<std::size_t>(durationSeconds * kSampleRate);
    buffer->channels.assign(2, std::vector<float>(numFrames, value));
    return buffer;
}

AudioClip makeClip(float value, double startPositionSeconds, double durationSeconds) {
    AudioClip clip;
    clip.source = makeConstantBuffer(value, durationSeconds);
    clip.startPositionSeconds = startPositionSeconds;
    return clip;
}

class TrackBuilderTest : public ::testing::Test {
protected:
    TrackBuilderTest() : engine_(kMaxFramesPerBlock), mixer_(engine_), outputL_(kNumFrames), outputR_(kNumFrames) {
        engine_.prepare(kSampleRate);
    }

    void process(double positionSeconds) {
        outputPointers_ = {outputL_.data(), outputR_.data()};
        engine_.processBlock(std::span<float* const>(outputPointers_.data(), outputPointers_.size()), kNumFrames,
                              TransportSnapshot{.positionSeconds = positionSeconds});
    }

    // MidiClipPlayerNode only reads a real transport position when
    // musicalPositionValid/tempoValid are set (otherwise it free-runs on its
    // own sample counter, see its own class comment) — Midi track tests use
    // this instead of process() above. positionBeats is passed explicitly
    // (not derived from a TempoMap) to keep this fixture independent of
    // tempo-map arithmetic; callers pick round numbers at an assumed 120 BPM.
    void processAtBeat(double positionBeats) {
        outputPointers_ = {outputL_.data(), outputR_.data()};
        engine_.processBlock(
            std::span<float* const>(outputPointers_.data(), outputPointers_.size()), kNumFrames,
            TransportSnapshot{.positionQuarterNotes = positionBeats, .musicalPositionValid = true, .tempoBpm = 120.0, .tempoValid = true});
    }

    GraphEngine engine_;
    Mixer mixer_;
    SignalsmithTimeStretch stretch_;
    std::vector<float> outputL_;
    std::vector<float> outputR_;
    std::vector<float*> outputPointers_;
};

TEST_F(TrackBuilderTest, SingleClipPlaysAtItsOwnStartPositionWithSilenceBeforeAndAfter) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.name = "Track 1";
    track.clips.push_back(makeClip(0.5f, /*startPositionSeconds=*/1.0, /*durationSeconds=*/0.5));

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process(0.5);  // before the clip's own start (1.0s)
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }

    process(1.2);  // inside [1.0, 1.5)
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.5f, 1e-5f);
    }

    process(2.0);  // after the clip's own end (1.5s)
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }
}

TEST_F(TrackBuilderTest, TwoNonOverlappingClipsEachPlayOnlyAtTheirOwnPosition) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.name = "Track 1";
    track.clips.push_back(makeClip(0.3f, 0.0, 1.0));
    track.clips.push_back(makeClip(0.7f, 2.0, 1.0));

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process(0.5);  // inside the first clip
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.3f, 1e-5f);
    }

    process(1.5);  // gap between the two clips
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }

    process(2.5);  // inside the second clip
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.7f, 1e-5f);
    }
}

TEST_F(TrackBuilderTest, OverlappingClipsAreSummedNotCrossfaded) {
    // Track's own doc comment (core/project/track.hpp) documents this as a
    // deliberate, simple V1 behavior: overlap is summed, not automatically
    // crossfaded.
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.clips.push_back(makeClip(0.2f, 0.0, 2.0));
    track.clips.push_back(makeClip(0.1f, 1.0, 2.0));  // overlaps [1.0, 2.0) with the first clip

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process(0.5);  // only the first clip is active
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.2f, 1e-5f);
    }

    process(1.5);  // both clips active: summed, not crossfaded
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.3f, 1e-5f);
    }

    process(2.5);  // only the second clip is active
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.1f, 1e-5f);
    }
}

TEST_F(TrackBuilderTest, EmptyTrackBuildsACleanSilentChannel) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.name = "Empty Track";

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    process(0.0);
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }
}

TEST_F(TrackBuilderTest, ChannelIsNamedAfterTheTrackAndRoutedToTheRequestedDestination) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.name = "Drums";
    track.clips.push_back(makeClip(0.4f, 0.0, 1.0));

    const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    ASSERT_LT(static_cast<std::size_t>(channelId), mixer_.channels().size());
    EXPECT_EQ(mixer_.channels()[static_cast<std::size_t>(channelId)].name, "Drums");

    process(0.5);  // reaching master proves the channel really routed to `master`
    for (float s : outputL_) {
        EXPECT_NEAR(s, 0.4f, 1e-5f);
    }
}

TEST_F(TrackBuilderTest, MidiTrackPlaysItsNoteAtItsOwnStartPositionWithSilenceBefore) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.name = "Synth";
    track.kind = TrackKind::Midi;

    MidiClip clip;
    clip.startPositionBeats = 2.0;  // 1.0s at the fixture's assumed 120 BPM
    MidiNoteEvent note;
    note.startBeat = 0.0;
    note.durationBeats = 100.0;
    note.pitch = 69;
    note.velocity = 127;
    clip.notes.push_back(note);
    track.midiClips.push_back(std::move(clip));

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    processAtBeat(0.0);  // before the clip's own start (beat 2.0)
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }

    processAtBeat(2.0);  // at the clip's own start: the note triggers
    const bool anySound = std::any_of(outputL_.begin(), outputL_.end(), [](float s) { return s != 0.0f; });
    EXPECT_TRUE(anySound);
}

TEST_F(TrackBuilderTest, EmptyMidiTrackBuildsACleanSilentChannel) {
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.name = "Empty Synth";
    track.kind = TrackKind::Midi;

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    processAtBeat(0.0);
    for (float s : outputL_) {
        EXPECT_FLOAT_EQ(s, 0.0f);
    }
}

TEST_F(TrackBuilderTest, MidiTrackChannelIsMonoAutoPannedIntoTheStereoMaster) {
    // The decisive check for the mono-synth-into-stereo-master topology
    // (track_builder.cpp's own comment): both device channels must carry
    // the note, not just one — proof the auto-added PanNode (Mixer::
    // addChannel, numInputChannels==1) actually routed it, not that the
    // channel silently only reached L.
    const MixerBusId master = mixer_.addMasterBus("Master", 2);
    Track track;
    track.kind = TrackKind::Midi;
    MidiClip clip;
    MidiNoteEvent note;
    note.startBeat = 0.0;
    note.durationBeats = 100.0;
    note.pitch = 69;
    note.velocity = 127;
    clip.notes.push_back(note);
    track.midiClips.push_back(std::move(clip));

    [[maybe_unused]] const auto channelId = buildTrack(track, master, engine_, mixer_, stretch_, nullptr);
    ASSERT_TRUE(engine_.build()) << engine_.lastErrorMessage();

    processAtBeat(0.0);
    const bool leftHasSound = std::any_of(outputL_.begin(), outputL_.end(), [](float s) { return s != 0.0f; });
    const bool rightHasSound = std::any_of(outputR_.begin(), outputR_.end(), [](float s) { return s != 0.0f; });
    EXPECT_TRUE(leftHasSound);
    EXPECT_TRUE(rightHasSound);
}

}  // namespace
}  // namespace daw::application
