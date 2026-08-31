#pragma once

#include "core/clip/audio_clip.hpp"
#include "core/graph/node_id.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/plugin_host/i_plugin_host.hpp"
#include "core/routing/mixer_types.hpp"

namespace daw::gui::arrangement {

// The subset of PlaybackEngine that clip-wiring code needs. Strategy classes (and anything else
// that only needs to wire a clip into the graph) depend on this instead of the concrete
// PlaybackEngine, so they don't drag in the whole audio engine as a link-time dependency and can
// be exercised in tests against a fake.
class IClipWiringEngine {
public:
    virtual ~IClipWiringEngine() = default;

    [[nodiscard]] virtual daw::core::graph::NodeId addAudioClipNode(
        daw::core::routing::MixerChannelId channelId, daw::core::clip::AudioClip clip) = 0;

    [[nodiscard]] virtual daw::core::graph::NodeId addMidiClipNode(daw::core::routing::MixerChannelId channelId,
                                                                     daw::core::midi::MidiClip clip) = 0;

    [[nodiscard]] virtual daw::core::graph::NodeId addInstrumentClipNode(
        daw::core::routing::MixerChannelId channelId, daw::core::midi::MidiClip clip,
        const daw::core::plugin_host::PluginDescriptor& instrumentDescriptor) = 0;
};

}
