#include "application/track_builder.hpp"

#include <memory>

#include "core/graph/nodes/clip_player_node.hpp"
#include "core/graph/nodes/midi_clip_player_node.hpp"
#include "core/project/track.hpp"
#include "dsp/clip/clip_renderer.hpp"

namespace daw::application {

using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::nodes::ClipPlayerNode;
using daw::core::graph::nodes::MidiClipPlayerNode;
using daw::core::midi::MidiClip;
using daw::core::project::Track;
using daw::core::project::TrackKind;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannelId;
using daw::core::tempo::TempoMap;
using daw::dsp::timestretch::ITimeStretchAlgorithm;

MixerChannelId buildTrack(const Track& track, MixerBusId destination, GraphEngine& graph, Mixer& mixer,
                           ITimeStretchAlgorithm& stretchAlgorithm, const TempoMap* tempoMap) {
    // A Midi track's only producer (MidiClipPlayerNode) is hard-mono (its
    // built-in verification synth, see midi_clip_player_node.hpp) — sizing
    // the channel to track.numChannels (meaningful for Audio tracks only)
    // would build a channel expecting stereo input from a mono producer.
    // Mixer::addChannel already auto-adds a PanNode for a 1-input-channel
    // channel, which is exactly what routes a mono synth into a stereo
    // master (the same topology the pre-Arrangement Piano Roll tab already
    // used, see ARCHITECTURE.md 20undecies).
    const std::uint32_t channelInputChannels = track.kind == TrackKind::Midi ? 1u : track.numChannels;
    const MixerChannelId channelId = mixer.addChannel(track.name, channelInputChannels, destination);
    const auto channelInput = mixer.channelInput(channelId);

    const bool empty = track.kind == TrackKind::Midi ? track.midiClips.empty() : track.clips.empty();
    if (empty) {
        // A Mixer channel's input is always a GainNode, and GraphEngine::
        // build() rejects a node that expects input channels but has zero
        // incoming connections. An empty track (no clips yet — an ordinary,
        // reachable state: a track just added, before the first clip lands
        // on it) still needs its channel to exist and build cleanly, so
        // wire a single placeholder ClipPlayerNode with a correctly-
        // channeled but 0-frame buffer: its own numFrames()==0 branch
        // (clip_player_node.cpp) already outputs silence unconditionally —
        // reusing an already-tested code path instead of adding a new one
        // (including for an empty Midi track: a 0-frame ClipPlayerNode is
        // just as silent as an empty MidiClipPlayerNode would be, without
        // inventing a second placeholder mechanism).
        auto placeholder = std::make_shared<AudioSampleBuffer>();
        placeholder->channels.resize(channelInputChannels);
        auto node = std::make_unique<ClipPlayerNode>(std::move(placeholder), 0.0, false);
        const auto nodeId = graph.addNode(std::move(node));
        graph.connect(nodeId, channelInput);
        return channelId;
    }

    if (track.kind == TrackKind::Midi) {
        for (const auto& clip : track.midiClips) {
            auto node = std::make_unique<MidiClipPlayerNode>(std::make_shared<const MidiClip>(clip));
            const auto nodeId = graph.addNode(std::move(node));
            graph.connect(nodeId, channelInput);
        }
        return channelId;
    }

    for (const auto& clip : track.clips) {
        auto buffer = daw::dsp::clip::prepareClipBuffer(clip, stretchAlgorithm, tempoMap);
        auto node = std::make_unique<ClipPlayerNode>(std::move(buffer), clip.startPositionSeconds, clip.loopEnabled);
        const auto nodeId = graph.addNode(std::move(node));
        graph.connect(nodeId, channelInput);
    }

    return channelId;
}

}  // namespace daw::application
