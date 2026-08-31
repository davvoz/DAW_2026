#include "gui/arrangement/clip_kind_strategy.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace daw::gui::arrangement {

using daw::core::clip::AudioClip;
using daw::core::graph::NodeId;
using daw::core::midi::MidiClip;
using daw::core::project::TrackKind;
using daw::core::tempo::TempoMap;

namespace {
constexpr double kMinClipSeconds = 0.05;
constexpr double kMinClipBeats = 0.0625;
constexpr double kDefaultMidiClipBeats = 4.0;
}

double clipDurationSeconds(const AudioClip& clip) {
    if (!clip.source || clip.source->sampleRate <= 0.0) {
        return 0.0;
    }
    const double sourceDuration = static_cast<double>(clip.source->numFrames()) / clip.source->sampleRate;
    const double available = std::max(0.0, sourceDuration - clip.sourceOffsetSeconds);
    return clip.sourceLengthSeconds.has_value() ? std::min(*clip.sourceLengthSeconds, available) : available;
}

double midiClipDurationBeats(const MidiClip& clip) {
    if (clip.lengthBeats.has_value()) {
        return std::max(0.0, *clip.lengthBeats);
    }
    double maxEnd = 0.0;
    for (const auto& note : clip.notes) {
        maxEnd = std::max(maxEnd, note.startBeat + note.durationBeats);
    }
    if (clip.loopEnabled && clip.loopRegion.isValid()) {
        maxEnd = std::max(maxEnd, clip.loopRegion.length());
    }
    return maxEnd > 0.0 ? maxEnd : kDefaultMidiClipBeats;
}

namespace {

class AudioClipKindStrategy final : public IClipKindStrategy {
public:
    std::size_t clipCount(const ArrangementTrack& track) const override { return track.clips.size(); }
    std::string label(const ArrangementTrack& track, std::size_t clipIndex) const override {
        return track.clips[clipIndex].label;
    }

    double startSeconds(const ArrangementTrack& track, std::size_t clipIndex, const TempoMap&) const override {
        return track.clips[clipIndex].clip.startPositionSeconds;
    }
    double durationSeconds(const ArrangementTrack& track, std::size_t clipIndex, const TempoMap&) const override {
        return clipDurationSeconds(track.clips[clipIndex].clip);
    }
    double sourceOffsetSecondsAtDragBegin(const ArrangementTrack& track, std::size_t clipIndex) const override {
        return track.clips[clipIndex].clip.sourceOffsetSeconds;
    }

    bool supportsTrimStart() const override { return true; }

    void moveTo(ArrangementTrack& track, std::size_t clipIndex, double rawNewStartSeconds,
                const SnapContext& snap) const override {
        AudioClip& clip = track.clips[clipIndex].clip;
        clip.startPositionSeconds = std::max(0.0, snapSecondsToGrid(rawNewStartSeconds, snap));
    }

    void trimStart(ArrangementTrack& track, std::size_t clipIndex, const DragBeginSnapshot& begin,
                   double rawDeltaSeconds, const SnapContext& snap) const override {
        AudioClip& clip = track.clips[clipIndex].clip;
        double deltaSeconds =
            snapSecondsToGrid(begin.startPositionSeconds + rawDeltaSeconds, snap) - begin.startPositionSeconds;
        deltaSeconds = std::max(deltaSeconds, -begin.sourceOffsetSeconds);
        deltaSeconds = std::max(deltaSeconds, -begin.startPositionSeconds);
        deltaSeconds = std::min(deltaSeconds, begin.lengthSeconds - kMinClipSeconds);
        clip.sourceOffsetSeconds = begin.sourceOffsetSeconds + deltaSeconds;
        clip.startPositionSeconds = begin.startPositionSeconds + deltaSeconds;
        clip.sourceLengthSeconds = begin.lengthSeconds - deltaSeconds;
    }

    void trimEnd(ArrangementTrack& track, std::size_t clipIndex, const DragBeginSnapshot& begin,
                 double rawDeltaSeconds, const SnapContext& snap) const override {
        AudioClip& clip = track.clips[clipIndex].clip;
        const double sourceDurationTotal = clip.source && clip.source->sampleRate > 0.0
                                                ? static_cast<double>(clip.source->numFrames()) / clip.source->sampleRate
                                                : 0.0;
        const double available = std::max(kMinClipSeconds, sourceDurationTotal - begin.sourceOffsetSeconds);
        const double rawLength = begin.lengthSeconds + rawDeltaSeconds;
        const double snappedLength =
            snapSecondsToGrid(begin.startPositionSeconds + rawLength, snap) - begin.startPositionSeconds;
        clip.sourceLengthSeconds = std::clamp(snappedLength, kMinClipSeconds, available);
    }

    void removeAt(ArrangementTrack& track, std::size_t clipIndex) const override {
        track.clips.erase(track.clips.begin() + static_cast<std::ptrdiff_t>(clipIndex));
    }

    std::optional<NodeId> wiredNode(const ArrangementTrack& track, std::size_t clipIndex) const override {
        return track.clips[clipIndex].wiredNode;
    }
    void clearWiredNode(ArrangementTrack& track, std::size_t clipIndex) const override {
        track.clips[clipIndex].wiredNode.reset();
    }
    void setWiredNode(ArrangementTrack& track, std::size_t clipIndex, NodeId node) const override {
        track.clips[clipIndex].wiredNode = node;
    }

    std::optional<NodeId> wireClip(ArrangementTrack& track, std::size_t clipIndex,
                                    IClipWiringEngine& engine) const override {
        const AudioClip& clip = track.clips[clipIndex].clip;
        if (!clip.source) {
            // A clip with no loaded audio (missing/renamed source file, or a generated clip whose
            // source isn't persisted) would build a 0-channel ClipPlayerNode. GraphEngine::build()
            // rejects a channel-count mismatch for the *entire* graph, not just this node -- wiring
            // it in would silence every other track.
            return std::nullopt;
        }
        return engine.addAudioClipNode(*track.wiredChannel, clip);
    }
};

class MidiClipKindStrategy final : public IClipKindStrategy {
public:
    std::size_t clipCount(const ArrangementTrack& track) const override { return track.midiClips.size(); }
    std::string label(const ArrangementTrack& track, std::size_t clipIndex) const override {
        return track.midiClips[clipIndex].clip.name;
    }

    double startSeconds(const ArrangementTrack& track, std::size_t clipIndex,
                         const TempoMap& tempoMap) const override {
        return tempoMap.beatToSeconds(track.midiClips[clipIndex].clip.startPositionBeats);
    }
    double durationSeconds(const ArrangementTrack& track, std::size_t clipIndex,
                            const TempoMap& tempoMap) const override {
        const MidiClip& clip = track.midiClips[clipIndex].clip;
        const double startSeconds = tempoMap.beatToSeconds(clip.startPositionBeats);
        const double endSeconds = tempoMap.beatToSeconds(clip.startPositionBeats + midiClipDurationBeats(clip));
        return endSeconds - startSeconds;
    }
    double sourceOffsetSecondsAtDragBegin(const ArrangementTrack&, std::size_t) const override { return 0.0; }

    bool supportsTrimStart() const override { return false; }

    void moveTo(ArrangementTrack& track, std::size_t clipIndex, double rawNewStartSeconds,
                const SnapContext& snap) const override {
        MidiClip& clip = track.midiClips[clipIndex].clip;
        const double newSeconds = std::max(0.0, rawNewStartSeconds);
        clip.startPositionBeats = snapBeatsToGrid(snap.tempoMap.secondsToBeat(newSeconds), snap);
    }

    void trimStart(ArrangementTrack&, std::size_t, const DragBeginSnapshot&, double,
                   const SnapContext&) const override {
        // MIDI clips don't support left-trim (supportsTrimStart() == false); no handle is ever
        // drawn or hit-tested for them, so this is never reached.
    }

    void trimEnd(ArrangementTrack& track, std::size_t clipIndex, const DragBeginSnapshot& begin,
                 double rawDeltaSeconds, const SnapContext& snap) const override {
        MidiClip& clip = track.midiClips[clipIndex].clip;
        const double endSecondsAtDragBegin = begin.startPositionSeconds + begin.lengthSeconds;
        const double newEndSeconds = endSecondsAtDragBegin + rawDeltaSeconds;
        const double newLengthBeats =
            snapBeatsToGrid(snap.tempoMap.secondsToBeat(newEndSeconds), snap) - clip.startPositionBeats;
        clip.lengthBeats = std::max(kMinClipBeats, newLengthBeats);
    }

    void removeAt(ArrangementTrack& track, std::size_t clipIndex) const override {
        track.midiClips.erase(track.midiClips.begin() + static_cast<std::ptrdiff_t>(clipIndex));
    }

    std::optional<NodeId> wiredNode(const ArrangementTrack& track, std::size_t clipIndex) const override {
        return track.midiClips[clipIndex].wiredNode;
    }
    void clearWiredNode(ArrangementTrack& track, std::size_t clipIndex) const override {
        track.midiClips[clipIndex].wiredNode.reset();
    }
    void setWiredNode(ArrangementTrack& track, std::size_t clipIndex, NodeId node) const override {
        track.midiClips[clipIndex].wiredNode = node;
    }

    std::optional<NodeId> wireClip(ArrangementTrack& track, std::size_t clipIndex,
                                    IClipWiringEngine& engine) const override {
        const MidiClip& clip = track.midiClips[clipIndex].clip;
        if (track.instrument.has_value()) {
            return engine.addInstrumentClipNode(*track.wiredChannel, clip, *track.instrument);
        }
        return engine.addMidiClipNode(*track.wiredChannel, clip);
    }
};

}  // namespace

const IClipKindStrategy& clipKindStrategy(TrackKind kind) {
    static const AudioClipKindStrategy audioStrategy;
    static const MidiClipKindStrategy midiStrategy;
    static const std::array<const IClipKindStrategy*, 2> strategies{&audioStrategy, &midiStrategy};
    return *strategies[static_cast<std::size_t>(kind)];
}

}
