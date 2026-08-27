#pragma once

#include <cstdint>

namespace daw::core::graph {

// Transport state visible to a graph node during one block, richer than a
// bare "position in seconds" (Fase 9's timelinePositionSeconds) because
// Fase 10 (Plugin Host) needs to translate this into VST3's ProcessContext
// / CLAP's clap_event_transport, both of which carry an integer sample
// position, a validity-flagged tempo, a validity-flagged time signature,
// and playing/looping/recording state — not just seconds. Nested inside
// AudioBlockContext rather than flattened onto it or added as a second
// process() parameter (see ARCHITECTURE.md Fase 10, decisione 1): built-in
// nodes that don't care about transport (Gain, Pan, Oscillator) are
// unaffected either way.
//
// Populated by whoever drives GraphEngine::processBlock() — GraphEngine
// itself only forwards it. AudioEngine (the only caller in the real
// playback path) fills positionSeconds/positionQuarterNotes/
// musicalPositionValid from its real Transport + TempoMap, and
// tempoBpm/tempoValid/timeSigNumerator/timeSigDenominator/timeSigValid from
// that same TempoMap and a sibling TimeSignatureMap, every block — see
// AudioEngine::onAudioBlock(). isPlaying/isLooping/isRecording and the loop
// bounds remain unpopulated placeholders (always their default value): no
// node reads them yet, so wiring them has been left for whenever one does.
// tools/gui_debug still passes a default-constructed TransportSnapshot{}.
struct TransportSnapshot {
    std::int64_t positionSamples{0};
    double positionSeconds{0.0};
    double positionQuarterNotes{0.0};
    bool musicalPositionValid{false};

    double tempoBpm{120.0};
    bool tempoValid{false};

    std::uint32_t timeSigNumerator{4};
    std::uint32_t timeSigDenominator{4};
    bool timeSigValid{false};

    bool isPlaying{false};
    bool isLooping{false};
    bool isRecording{false};
    double loopStartQuarterNotes{0.0};
    double loopEndQuarterNotes{0.0};
};

}  // namespace daw::core::graph
