#include "application/project_builder.hpp"

#include <memory>

#include "application/track_builder.hpp"
#include "core/graph/nodes/clip_player_node.hpp"

namespace daw::application {

using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::nodes::ClipPlayerNode;
using daw::core::project::Project;
using daw::core::routing::MixerBusId;
using daw::core::tempo::TempoMap;
using daw::dsp::timestretch::ITimeStretchAlgorithm;

void buildProject(const Project& project, MixerBusId destination, GraphEngine& graph, Mixer& mixer,
                   ITimeStretchAlgorithm& stretchAlgorithm, const TempoMap* tempoMap) {
    if (project.tracks.empty()) {
        // Same reasoning as buildTrack()'s own empty-track placeholder (see
        // track_builder.cpp): `destination`'s own GainNode always expects
        // input, and GraphEngine::build() rejects a node that needs input
        // but has zero incoming connections. A project with no tracks yet
        // is an ordinary reachable state (freshly created, before the
        // first track lands), not an error — wire one placeholder silent
        // ClipPlayerNode directly into it, reusing the same already-tested
        // silence-on-zero-frames code path.
        const auto& destinationBus = mixer.buses()[static_cast<std::uint32_t>(destination)];
        auto placeholder = std::make_shared<AudioSampleBuffer>();
        placeholder->channels.resize(destinationBus.numChannels);
        auto node = std::make_unique<ClipPlayerNode>(std::move(placeholder), 0.0, false);
        const auto nodeId = graph.addNode(std::move(node));
        graph.connect(nodeId, destinationBus.gainNodeId);
        return;
    }

    for (const auto& track : project.tracks) {
        [[maybe_unused]] const auto channelId = buildTrack(track, destination, graph, mixer, stretchAlgorithm, tempoMap);
    }
}

}  // namespace daw::application
