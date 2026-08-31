#include "gui/arrangement/clip_kind_strategy.hpp"

#include <memory>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::gui::arrangement {
namespace {

using daw::core::clip::AudioSampleBuffer;
using daw::core::plugin_host::PluginDescriptor;
using daw::core::project::TrackKind;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TimeSignatureMap;

// Records which IClipWiringEngine method was called instead of actually building a graph node --
// lets the dispatch logic in wireClip() (audio / built-in-synth MIDI / hosted-instrument MIDI) be
// tested without a real PlaybackEngine (audio device, VST3 host, etc.).
class FakeClipWiringEngine final : public IClipWiringEngine {
public:
    enum class Called { None, Audio, Midi, Instrument };

    Called called{Called::None};
    PluginDescriptor lastInstrumentDescriptor;

    daw::core::graph::NodeId addAudioClipNode(daw::core::routing::MixerChannelId,
                                               daw::core::clip::AudioClip) override {
        called = Called::Audio;
        return static_cast<daw::core::graph::NodeId>(1);
    }
    daw::core::graph::NodeId addMidiClipNode(daw::core::routing::MixerChannelId,
                                              daw::core::midi::MidiClip) override {
        called = Called::Midi;
        return static_cast<daw::core::graph::NodeId>(2);
    }
    daw::core::graph::NodeId addInstrumentClipNode(daw::core::routing::MixerChannelId,
                                                    daw::core::midi::MidiClip,
                                                    const PluginDescriptor& instrumentDescriptor) override {
        called = Called::Instrument;
        lastInstrumentDescriptor = instrumentDescriptor;
        return static_cast<daw::core::graph::NodeId>(3);
    }
};

std::shared_ptr<const AudioSampleBuffer> makeBuffer(double seconds, double sampleRate = 44100.0) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = sampleRate;
    buffer->channels.assign(1, std::vector<float>(static_cast<std::size_t>(seconds * sampleRate), 0.0f));
    return buffer;
}

ArrangementTrack makeAudioTrackWithOneClip(double startSeconds, double durationSeconds) {
    ArrangementTrack track;
    track.kind = TrackKind::Audio;
    ArrangementClip clip;
    clip.clip.source = makeBuffer(durationSeconds);
    clip.clip.startPositionSeconds = startSeconds;
    track.clips.push_back(std::move(clip));
    return track;
}

ArrangementTrack makeMidiTrackWithOneClip(double startBeats) {
    ArrangementTrack track;
    track.kind = TrackKind::Midi;
    ArrangementMidiClip clip;
    clip.clip.startPositionBeats = startBeats;
    track.midiClips.push_back(std::move(clip));
    return track;
}

TEST(ClipKindStrategyTest, LookupPicksTheMatchingStrategy) {
    EXPECT_TRUE(clipKindStrategy(TrackKind::Audio).supportsTrimStart());
    EXPECT_FALSE(clipKindStrategy(TrackKind::Midi).supportsTrimStart());
}

TEST(ClipKindStrategyTest, AudioStartAndDurationReadDirectlyFromTheClip) {
    const TempoMap tempoMap;
    ArrangementTrack track = makeAudioTrackWithOneClip(2.0, 3.0);
    const auto& strategy = clipKindStrategy(TrackKind::Audio);

    EXPECT_EQ(strategy.clipCount(track), 1u);
    EXPECT_DOUBLE_EQ(strategy.startSeconds(track, 0, tempoMap), 2.0);
    EXPECT_NEAR(strategy.durationSeconds(track, 0, tempoMap), 3.0, 1e-9);
}

TEST(ClipKindStrategyTest, AudioMoveToClampsToZero) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSignatureMap;
    ArrangementTrack track = makeAudioTrackWithOneClip(2.0, 3.0);
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/false};

    clipKindStrategy(TrackKind::Audio).moveTo(track, 0, -5.0, snap);
    EXPECT_DOUBLE_EQ(track.clips[0].clip.startPositionSeconds, 0.0);
}

TEST(ClipKindStrategyTest, AudioTrimEndClampsToMinimumAndAvailableSourceLength) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSignatureMap;
    ArrangementTrack track = makeAudioTrackWithOneClip(0.0, 5.0);
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/false};
    const auto& strategy = clipKindStrategy(TrackKind::Audio);

    DragBeginSnapshot begin;
    begin.startPositionSeconds = 0.0;
    begin.sourceOffsetSeconds = 0.0;
    begin.lengthSeconds = 5.0;

    // Dragging the right edge far past the end of the 5s source clamps to the source length.
    strategy.trimEnd(track, 0, begin, /*rawDeltaSeconds=*/100.0, snap);
    EXPECT_NEAR(track.clips[0].clip.sourceLengthSeconds.value_or(0.0), 5.0, 1e-6);

    // Dragging it far to the left clamps to the minimum clip length, not zero/negative.
    strategy.trimEnd(track, 0, begin, /*rawDeltaSeconds=*/-100.0, snap);
    EXPECT_GT(track.clips[0].clip.sourceLengthSeconds.value_or(0.0), 0.0);
}

TEST(ClipKindStrategyTest, MidiDurationComesFromTempoMapConversion) {
    const TempoMap tempoMap;  // constant 120 BPM: 1 beat == 0.5s.
    ArrangementTrack track = makeMidiTrackWithOneClip(2.0);
    const auto& strategy = clipKindStrategy(TrackKind::Midi);

    // No notes/lengthBeats set: falls back to the 4-beat default -> 2s at 120 BPM.
    EXPECT_NEAR(strategy.durationSeconds(track, 0, tempoMap), 2.0, 1e-9);
    EXPECT_NEAR(strategy.startSeconds(track, 0, tempoMap), 1.0, 1e-9);
}

TEST(ClipKindStrategyTest, MidiMoveToSnapsInTheBeatDomain) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSignatureMap;
    ArrangementTrack track = makeMidiTrackWithOneClip(0.0);
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/true};

    // 0.74s -> 1.48 beats -> snaps to 1 beat.
    clipKindStrategy(TrackKind::Midi).moveTo(track, 0, 0.74, snap);
    EXPECT_DOUBLE_EQ(track.midiClips[0].clip.startPositionBeats, 1.0);
}

TEST(ClipKindStrategyTest, RemoveAtErasesTheClipForBothKinds) {
    ArrangementTrack audioTrack = makeAudioTrackWithOneClip(0.0, 1.0);
    clipKindStrategy(TrackKind::Audio).removeAt(audioTrack, 0);
    EXPECT_TRUE(audioTrack.clips.empty());

    ArrangementTrack midiTrack = makeMidiTrackWithOneClip(0.0);
    clipKindStrategy(TrackKind::Midi).removeAt(midiTrack, 0);
    EXPECT_TRUE(midiTrack.midiClips.empty());
}

TEST(ClipKindStrategyTest, WiredNodeRoundTripsThroughSetAndClearForAudio) {
    ArrangementTrack track = makeAudioTrackWithOneClip(0.0, 1.0);
    const auto& strategy = clipKindStrategy(TrackKind::Audio);
    const auto node = static_cast<daw::core::graph::NodeId>(7);

    EXPECT_FALSE(strategy.wiredNode(track, 0).has_value());
    strategy.setWiredNode(track, 0, node);
    ASSERT_TRUE(strategy.wiredNode(track, 0).has_value());
    EXPECT_EQ(*strategy.wiredNode(track, 0), node);
    strategy.clearWiredNode(track, 0);
    EXPECT_FALSE(strategy.wiredNode(track, 0).has_value());
}

TEST(ClipKindStrategyTest, WiredNodeRoundTripsThroughSetAndClearForMidi) {
    ArrangementTrack track = makeMidiTrackWithOneClip(0.0);
    const auto& strategy = clipKindStrategy(TrackKind::Midi);
    const auto node = static_cast<daw::core::graph::NodeId>(3);

    EXPECT_FALSE(strategy.wiredNode(track, 0).has_value());
    strategy.setWiredNode(track, 0, node);
    ASSERT_TRUE(strategy.wiredNode(track, 0).has_value());
    EXPECT_EQ(*strategy.wiredNode(track, 0), node);
    strategy.clearWiredNode(track, 0);
    EXPECT_FALSE(strategy.wiredNode(track, 0).has_value());
}

TEST(ClipKindStrategyTest, WireClipRoutesAudioClipWithSourceToAddAudioClipNode) {
    ArrangementTrack track = makeAudioTrackWithOneClip(0.0, 1.0);
    track.wiredChannel = static_cast<daw::core::routing::MixerChannelId>(0);
    FakeClipWiringEngine engine;

    const auto node = clipKindStrategy(TrackKind::Audio).wireClip(track, 0, engine);
    EXPECT_EQ(engine.called, FakeClipWiringEngine::Called::Audio);
    ASSERT_TRUE(node.has_value());
    EXPECT_EQ(*node, static_cast<daw::core::graph::NodeId>(1));
}

TEST(ClipKindStrategyTest, WireClipSkipsAudioClipWithNoLoadedSource) {
    ArrangementTrack track;
    track.kind = TrackKind::Audio;
    track.clips.push_back(ArrangementClip{});  // clip.clip.source left null.
    track.wiredChannel = static_cast<daw::core::routing::MixerChannelId>(0);
    FakeClipWiringEngine engine;

    const auto node = clipKindStrategy(TrackKind::Audio).wireClip(track, 0, engine);
    EXPECT_EQ(engine.called, FakeClipWiringEngine::Called::None);
    EXPECT_FALSE(node.has_value());
}

TEST(ClipKindStrategyTest, WireClipRoutesMidiClipWithoutInstrumentToTheBuiltInSynth) {
    ArrangementTrack track = makeMidiTrackWithOneClip(0.0);
    track.wiredChannel = static_cast<daw::core::routing::MixerChannelId>(0);
    ASSERT_FALSE(track.instrument.has_value());
    FakeClipWiringEngine engine;

    const auto node = clipKindStrategy(TrackKind::Midi).wireClip(track, 0, engine);
    EXPECT_EQ(engine.called, FakeClipWiringEngine::Called::Midi);
    ASSERT_TRUE(node.has_value());
    EXPECT_EQ(*node, static_cast<daw::core::graph::NodeId>(2));
}

TEST(ClipKindStrategyTest, WireClipRoutesMidiClipWithInstrumentToTheHostedPlugin) {
    ArrangementTrack track = makeMidiTrackWithOneClip(0.0);
    track.wiredChannel = static_cast<daw::core::routing::MixerChannelId>(0);
    PluginDescriptor descriptor;
    descriptor.name = "Test Synth";
    track.instrument = descriptor;
    FakeClipWiringEngine engine;

    const auto node = clipKindStrategy(TrackKind::Midi).wireClip(track, 0, engine);
    EXPECT_EQ(engine.called, FakeClipWiringEngine::Called::Instrument);
    EXPECT_EQ(engine.lastInstrumentDescriptor.name, "Test Synth");
    ASSERT_TRUE(node.has_value());
    EXPECT_EQ(*node, static_cast<daw::core::graph::NodeId>(3));
}

}

}
