#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/midi/midi_clip.hpp"

namespace daw::core::project {

// Which of `clips`/`midiClips` a track actually plays — a track is one or
// the other, the same track/instrument-type split every mainstream DAW
// makes, not a container for both formats interleaved on one channel (see
// ARCHITECTURE.md, "Arrangement view unificata"). `application::buildTrack`
// reads only the vector matching `kind`; the other is expected empty (not
// enforced here, same "trust domain data, validate at the boundary"
// convention as WarpMarkerTrack/TempoMap elsewhere in Core).
enum class TrackKind {
    Audio,
    Midi,
};

// A named group of AudioClips placed on the project timeline — the
// container AudioClip's own doc comment has anticipated since Fase 9 ("a
// future Timeline/Track container, not yet built, will hold one of per
// placed region"). Pure domain data: no graph or mixer wiring here (that's
// application::buildTrack's job) — the same "Core knows no concrete detail"
// principle as every other Core type.
//
// A clip's position on the track is its own `startPositionSeconds`
// (AudioClip), independent of where it sits in `clips` — this vector is
// unordered with respect to the timeline, not a playback sequence. Two
// clips whose ranges overlap are summed when built (see
// application::buildTrack), not automatically crossfaded: an intentional,
// simple default for this first cut, not a claim that overlap never needs
// a real crossfade.
//
// MIDI tracks (MidiClip, core/midi/midi_clip.hpp), post-Fase 14: the pattern
// anticipated above ("one player node per clip, fanned into one Mixer
// channel") applies to a MidiClipPlayerNode identically — see
// application::buildTrack. Each MidiClip already carries its own
// `startPositionBeats` (core/midi/midi_clip.hpp), the beat-space analog of
// AudioClip::startPositionSeconds, so no extra placement wrapper is needed
// here either.
struct Track {
    std::string name;
    TrackKind kind{TrackKind::Audio};
    std::uint32_t numChannels{2};  // Audio kind only: sizes the Mixer channel (application::buildTrack)
    std::vector<daw::core::clip::AudioClip> clips;         // Audio kind only
    std::vector<daw::core::midi::MidiClip> midiClips;       // Midi kind only
};

}  // namespace daw::core::project
