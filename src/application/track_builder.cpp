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

    const std::uint32_t channelInputChannels = track.kind == TrackKind::Midi ? 1u : track.numChannels;
    const MixerChannelId channelId = mixer.addChannel(track.name, channelInputChannels, destination);
    const auto channelInput = mixer.channelInput(channelId);

    const bool empty = track.kind == TrackKind::Midi ? track.midiClips.empty() : track.clips.empty();
    if (empty) {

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

}
