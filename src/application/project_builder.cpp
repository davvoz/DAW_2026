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

}
