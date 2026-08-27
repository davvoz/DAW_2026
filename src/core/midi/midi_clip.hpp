#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/looping/loop_region.hpp"
#include "core/midi/midi_event.hpp"

namespace daw::core::midi {

// A MIDI region placed on the project timeline — the MIDI analog of
// AudioClip (Fase 9), but inherently beat-based rather than seconds-based
// (there is no "native audio" for MIDI to warp against). No track/multi-clip
// container: same explicit gap AudioClip already left open.
//
// `loopRegion.mode` is always BeatSync by convention here (unlike AudioClip,
// where FreeSync is also meaningful for a warp-disabled clip) — MIDI has no
// native audio-time axis, so a free-running-seconds loop wouldn't mean
// anything. Not enforced, same "trust domain data" convention as AudioClip.
struct MidiClip {
    std::string name;
    double startPositionBeats{0.0};

    std::vector<MidiNoteEvent> notes;    // must stay sorted by startBeat
    std::vector<MidiCcEvent> ccEvents;   // must stay sorted by beat

    // Overrides the clip's own length past what its content alone implies
    // (nullopt, the default, means "exactly as long as its notes/loop
    // region" — see midiClipDurationBeats() in the Arrangement view). Same
    // optional-override convention as AudioClip::sourceLengthSeconds: set
    // when the user explicitly drags the clip's right edge on the timeline.
    // A value shorter than the content silences any note starting at or
    // after it (see MidiClipPlayerNode::process()) without deleting it —
    // trimming back out reveals it again, non-destructive the same way
    // audio trim is. A value longer than the content just adds trailing
    // silence.
    std::optional<double> lengthBeats{};

    bool loopEnabled{false};
    daw::core::looping::LoopRegion loopRegion{};
};

// Returns the value of the last `controller`/`channel` CC event at or before
// `beat`, or nullopt if none precedes it. CC is a step function in real
// MIDI: it holds its value until the next event, never interpolated — no
// sample-accurate automation here, that's Fase 13's job (see
// ARCHITECTURE.md Fase 12, decisione 4). Linear scan: clips in this phase
// are short, no need for a binary search over a sorted-by-beat assumption.
[[nodiscard]] inline std::optional<std::uint8_t> ccValueAtBeat(std::span<const MidiCcEvent> events,
                                                                  std::uint8_t controller, std::uint8_t channel,
                                                                  double beat) noexcept {
    std::optional<std::uint8_t> result;
    double resultBeat = 0.0;
    for (const auto& event : events) {
        if (event.controller != controller || event.channel != channel || event.beat > beat) {
            continue;
        }
        if (!result.has_value() || event.beat >= resultBeat) {
            result = event.value;
            resultBeat = event.beat;
        }
    }
    return result;
}

}  // namespace daw::core::midi
