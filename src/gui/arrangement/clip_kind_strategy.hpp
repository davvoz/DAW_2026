#pragma once

#include <cstddef>
#include <optional>
#include <string>

#include "core/clip/audio_clip.hpp"
#include "core/graph/node_id.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/project/track.hpp"
#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/arrangement_types.hpp"
#include "gui/arrangement/grid_snap.hpp"
#include "gui/arrangement/i_clip_wiring_engine.hpp"

namespace daw::gui::arrangement {

[[nodiscard]] double clipDurationSeconds(const daw::core::clip::AudioClip& clip);
[[nodiscard]] double midiClipDurationBeats(const daw::core::midi::MidiClip& clip);

// Snapshot of a clip's position/length taken when a drag begins. Trim math is computed as a
// full delta from this fixed baseline every frame (matching the original per-frame drag
// handling) rather than compounding incremental per-frame deltas.
struct DragBeginSnapshot {
    double startPositionSeconds{0.0};
    double sourceOffsetSeconds{0.0};  // only meaningful when supportsTrimStart() is true
    double lengthSeconds{0.0};
};

// Every operation that differs between an audio clip and a MIDI clip -- position, duration,
// drag/trim math, engine wiring, removal -- goes through this interface instead of a
// `kind == Audio ? ... : ...` branch at each call site. `clipKindStrategy()` below is the one
// lookup table that replaces those branches everywhere a clip is touched.
class IClipKindStrategy {
public:
    virtual ~IClipKindStrategy() = default;

    [[nodiscard]] virtual std::size_t clipCount(const ArrangementTrack& track) const = 0;
    [[nodiscard]] virtual std::string label(const ArrangementTrack& track, std::size_t clipIndex) const = 0;

    [[nodiscard]] virtual double startSeconds(const ArrangementTrack& track, std::size_t clipIndex,
                                               const daw::core::tempo::TempoMap& tempoMap) const = 0;
    [[nodiscard]] virtual double durationSeconds(const ArrangementTrack& track, std::size_t clipIndex,
                                                  const daw::core::tempo::TempoMap& tempoMap) const = 0;
    [[nodiscard]] virtual double sourceOffsetSecondsAtDragBegin(const ArrangementTrack& track,
                                                                 std::size_t clipIndex) const = 0;

    // Whether a "trim start" (left edge) handle applies to this kind. MIDI clips only expose
    // a move and a trim-end handle.
    [[nodiscard]] virtual bool supportsTrimStart() const = 0;

    virtual void moveTo(ArrangementTrack& track, std::size_t clipIndex, double rawNewStartSeconds,
                         const SnapContext& snap) const = 0;
    // Only ever called when supportsTrimStart() is true.
    virtual void trimStart(ArrangementTrack& track, std::size_t clipIndex, const DragBeginSnapshot& begin,
                            double rawDeltaSeconds, const SnapContext& snap) const = 0;
    virtual void trimEnd(ArrangementTrack& track, std::size_t clipIndex, const DragBeginSnapshot& begin,
                          double rawDeltaSeconds, const SnapContext& snap) const = 0;

    virtual void removeAt(ArrangementTrack& track, std::size_t clipIndex) const = 0;

    [[nodiscard]] virtual std::optional<daw::core::graph::NodeId> wiredNode(const ArrangementTrack& track,
                                                                             std::size_t clipIndex) const = 0;
    virtual void clearWiredNode(ArrangementTrack& track, std::size_t clipIndex) const = 0;
    virtual void setWiredNode(ArrangementTrack& track, std::size_t clipIndex,
                               daw::core::graph::NodeId node) const = 0;

    // Wires clipIndex's clip into the engine and returns the resulting node, or nullopt if the
    // clip should not be wired at all (e.g. an audio clip with no loaded source). This is the one
    // place that picks between the audio path, the built-in-synth MIDI path, and the hosted-
    // instrument MIDI path -- callers don't branch on track.kind or track.instrument themselves.
    [[nodiscard]] virtual std::optional<daw::core::graph::NodeId> wireClip(ArrangementTrack& track,
                                                                            std::size_t clipIndex,
                                                                            IClipWiringEngine& engine) const = 0;
};

[[nodiscard]] const IClipKindStrategy& clipKindStrategy(daw::core::project::TrackKind kind);

}
