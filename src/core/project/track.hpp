#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/midi/midi_clip.hpp"

namespace daw::core::project {

enum class TrackKind {
    Audio,
    Midi,
};

struct Track {
    std::string name;
    TrackKind kind{TrackKind::Audio};
    std::uint32_t numChannels{2};
    std::vector<daw::core::clip::AudioClip> clips;
    std::vector<daw::core::midi::MidiClip> midiClips;
};

}
