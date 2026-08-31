#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/graph/node_id.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/plugin_host/i_plugin_host.hpp"
#include "core/project/track.hpp"
#include "core/routing/mixer_types.hpp"

namespace daw::gui::arrangement {

struct ArrangementClip {
    daw::core::clip::AudioClip clip;
    std::string label;

    // Wav file this clip's audio was loaded from; empty for clips whose source is generated
    // (e.g. the demo tone) rather than loaded from disk. Used to reload clip.source on project open.
    std::string sourcePath;

    std::optional<daw::core::graph::NodeId> wiredNode;
};

struct ArrangementMidiClip {
    daw::core::midi::MidiClip clip;

    std::optional<daw::core::graph::NodeId> wiredNode;
};

struct ArrangementPluginInsert {
    daw::core::plugin_host::PluginDescriptor descriptor;
    bool bypassed{false};

    std::optional<daw::core::graph::NodeId> wiredNode;
};

struct ArrangementTrack {
    std::string name;
    daw::core::project::TrackKind kind{daw::core::project::TrackKind::Audio};
    std::uint32_t numChannels{2};
    std::vector<ArrangementClip> clips;
    std::vector<ArrangementMidiClip> midiClips;
    std::vector<ArrangementPluginInsert> insertChain;

    // A hosted VST3 instrument replacing the built-in synth for this track's MIDI clips; unset
    // means "use the built-in SimpleSynthVoice-based synth". Changing it must set dirty = true so
    // syncDirtyTracks() re-wires every clip with (or without) the instrument.
    std::optional<daw::core::plugin_host::PluginDescriptor> instrument;

    std::optional<daw::core::routing::MixerChannelId> wiredChannel;

    bool dirty{true};
};

}
