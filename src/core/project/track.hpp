#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/plugin_host/i_plugin_host.hpp"

namespace daw::core::project {

enum class TrackKind {
    Audio,
    Midi,
};

struct TrackPluginInsert {
    daw::core::plugin_host::PluginDescriptor descriptor;
    bool bypassed{false};
};

struct Track {
    std::string name;
    TrackKind kind{TrackKind::Audio};
    std::uint32_t numChannels{2};
    std::vector<daw::core::clip::AudioClip> clips;
    std::vector<daw::core::midi::MidiClip> midiClips;
    std::vector<TrackPluginInsert> insertChain;

    // A hosted VST3 instrument replacing the built-in synth for this track's MIDI clips; unset
    // means "use the built-in SimpleSynthVoice-based synth" (the pre-existing behavior).
    std::optional<daw::core::plugin_host::PluginDescriptor> instrument;
};

}
