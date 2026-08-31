#include "gui/arrangement/clipboard_controller.hpp"

#include <limits>
#include <utility>

#include "gui/arrangement/clip_kind_strategy.hpp"
#include "gui/backend/playback_engine.hpp"

namespace daw::gui::arrangement {

using daw::core::project::TrackKind;
using daw::core::tempo::TempoMap;
using daw::gui::backend::PlaybackEngine;

void ClipboardController::copySelection(const std::vector<ArrangementTrack>& tracks, const SelectionModel& selection,
                                         std::string& statusMessage) {
    if (!selection.selectedTracks().empty()) {
        trackClipboard_.clear();
        clipClipboard_.clear();
        for (const std::size_t idx : selection.selectedTracks()) {
            if (idx >= tracks.size()) {
                continue;
            }
            ArrangementTrack copy = tracks[idx];
            copy.wiredChannel.reset();
            for (auto& clip : copy.clips) {
                clip.wiredNode.reset();
            }
            for (auto& clip : copy.midiClips) {
                clip.wiredNode.reset();
            }
            trackClipboard_.push_back(std::move(copy));
        }
        if (!trackClipboard_.empty()) {
            statusMessage = std::to_string(trackClipboard_.size()) + " traccia/e copiata/e (Ctrl+V per incollarle).";
        }
        return;
    }

    if (selection.selectedClips().empty()) {
        return;
    }

    trackClipboard_.clear();
    clipClipboard_.clear();

    // Audio clips and MIDI clips are anchored to two independent baselines: each kind's entries
    // stay offset from the earliest *same-kind* clip in the selection, not from a single shared
    // point -- paste() later re-anchors each group to the playhead independently.
    double earliestSeconds = std::numeric_limits<double>::max();
    double earliestBeats = std::numeric_limits<double>::max();
    for (const auto& sel : selection.selectedClips()) {
        if (sel.trackIndex >= tracks.size()) {
            continue;
        }
        const ArrangementTrack& sourceTrack = tracks[sel.trackIndex];
        if (sourceTrack.kind == TrackKind::Midi) {
            if (sel.clipIndex < sourceTrack.midiClips.size()) {
                earliestBeats = std::min(earliestBeats, sourceTrack.midiClips[sel.clipIndex].clip.startPositionBeats);
            }
        } else {
            if (sel.clipIndex < sourceTrack.clips.size()) {
                earliestSeconds =
                    std::min(earliestSeconds, sourceTrack.clips[sel.clipIndex].clip.startPositionSeconds);
            }
        }
    }

    for (const auto& sel : selection.selectedClips()) {
        if (sel.trackIndex >= tracks.size()) {
            continue;
        }
        const ArrangementTrack& sourceTrack = tracks[sel.trackIndex];
        ClipboardEntry entry;
        entry.sourceTrackIndex = sel.trackIndex;
        if (sourceTrack.kind == TrackKind::Midi) {
            if (sel.clipIndex >= sourceTrack.midiClips.size()) {
                continue;
            }
            entry.isMidi = true;
            entry.midiClip = sourceTrack.midiClips[sel.clipIndex];
            entry.midiClip.wiredNode.reset();
            entry.relativeOffsetBeats = entry.midiClip.clip.startPositionBeats - earliestBeats;
        } else {
            if (sel.clipIndex >= sourceTrack.clips.size()) {
                continue;
            }
            entry.isMidi = false;
            entry.audioClip = sourceTrack.clips[sel.clipIndex];
            entry.audioClip.wiredNode.reset();
            entry.relativeOffsetSeconds = entry.audioClip.clip.startPositionSeconds - earliestSeconds;
        }
        clipClipboard_.push_back(std::move(entry));
    }

    if (!clipClipboard_.empty()) {
        statusMessage =
            std::to_string(clipClipboard_.size()) + " clip copiata/e (Ctrl+V per incollarle alla posizione della playhead).";
    }
}

void ClipboardController::paste(std::vector<ArrangementTrack>& tracks, const PlaybackEngine& engine,
                                 const TempoMap& tempoMap, SelectionModel& selection, std::string& statusMessage) {
    if (!trackClipboard_.empty()) {
        selection.clearTrackSelection();
        selection.clearClipSelection();
        selection.setCurrent(std::nullopt);
        for (const ArrangementTrack& sourceTrack : trackClipboard_) {
            ArrangementTrack copy = sourceTrack;
            copy.wiredChannel.reset();
            for (auto& clip : copy.clips) {
                clip.wiredNode.reset();
            }
            for (auto& clip : copy.midiClips) {
                clip.wiredNode.reset();
            }
            copy.dirty = true;
            tracks.push_back(std::move(copy));
            selection.addSelectedTrack(tracks.size() - 1);
        }
        statusMessage = std::to_string(trackClipboard_.size()) + " traccia/e incollata/e.";
        return;
    }

    if (clipClipboard_.empty() || tracks.empty()) {
        return;
    }

    const double playheadSeconds =
        engine.isLoaded() ? static_cast<double>(engine.playheadFrames()) / engine.sampleRate() : 0.0;
    const double playheadBeats = tempoMap.secondsToBeat(playheadSeconds);

    selection.clearClipSelection();
    std::size_t pastedCount = 0;
    for (const ClipboardEntry& entry : clipClipboard_) {
        const std::size_t targetTrackIndex = entry.sourceTrackIndex < tracks.size() ? entry.sourceTrackIndex : 0;
        ArrangementTrack& targetTrack = tracks[targetTrackIndex];
        if ((targetTrack.kind == TrackKind::Midi) != entry.isMidi) {
            continue;
        }

        if (entry.isMidi) {
            ArrangementMidiClip pasted = entry.midiClip;
            pasted.wiredNode.reset();
            pasted.clip.startPositionBeats = playheadBeats + entry.relativeOffsetBeats;
            targetTrack.midiClips.push_back(std::move(pasted));
            selection.addSelectedClip(ClipSelection{targetTrackIndex, targetTrack.midiClips.size() - 1});
        } else {
            ArrangementClip pasted = entry.audioClip;
            pasted.wiredNode.reset();
            pasted.clip.startPositionSeconds = playheadSeconds + entry.relativeOffsetSeconds;
            targetTrack.clips.push_back(std::move(pasted));
            selection.addSelectedClip(ClipSelection{targetTrackIndex, targetTrack.clips.size() - 1});
        }
        targetTrack.dirty = true;
        ++pastedCount;
    }

    if (pastedCount == 0) {
        statusMessage = "Impossibile incollare: la traccia di origine non e' piu' dello stesso tipo (audio/MIDI).";
        return;
    }
    selection.syncCurrentToLastSelectedClip();
    statusMessage = std::to_string(pastedCount) + " clip incollata/e.";
}

void ClipboardController::duplicateSelection(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                              const TempoMap& tempoMap, SelectionModel& selection,
                                              ProjectState& projectState, std::string& statusMessage) {
    if (!selection.selectedClips().empty()) {
        double earliestSeconds = std::numeric_limits<double>::max();
        double latestEndSeconds = std::numeric_limits<double>::lowest();
        double earliestBeats = std::numeric_limits<double>::max();
        double latestEndBeats = std::numeric_limits<double>::lowest();

        for (const auto& sel : selection.selectedClips()) {
            if (sel.trackIndex >= tracks.size()) {
                continue;
            }
            const ArrangementTrack& track = tracks[sel.trackIndex];
            if (track.kind == TrackKind::Midi) {
                if (sel.clipIndex >= track.midiClips.size()) {
                    continue;
                }
                const auto& clip = track.midiClips[sel.clipIndex].clip;
                earliestBeats = std::min(earliestBeats, clip.startPositionBeats);
                latestEndBeats = std::max(latestEndBeats, clip.startPositionBeats + midiClipDurationBeats(clip));
            } else {
                if (sel.clipIndex >= track.clips.size()) {
                    continue;
                }
                const auto& clip = track.clips[sel.clipIndex].clip;
                earliestSeconds = std::min(earliestSeconds, clip.startPositionSeconds);
                latestEndSeconds = std::max(latestEndSeconds, clip.startPositionSeconds + clipDurationSeconds(clip));
            }
        }

        const double offsetSeconds = latestEndSeconds > earliestSeconds ? (latestEndSeconds - earliestSeconds) : 0.0;
        const double offsetBeats = latestEndBeats > earliestBeats ? (latestEndBeats - earliestBeats) : 0.0;

        std::vector<ClipSelection> newSelection;
        for (const auto& sel : selection.selectedClips()) {
            if (sel.trackIndex >= tracks.size()) {
                continue;
            }
            ArrangementTrack& track = tracks[sel.trackIndex];
            if (track.kind == TrackKind::Midi) {
                if (sel.clipIndex >= track.midiClips.size()) {
                    continue;
                }
                ArrangementMidiClip copy = track.midiClips[sel.clipIndex];
                copy.wiredNode.reset();
                copy.clip.startPositionBeats += offsetBeats;
                track.midiClips.push_back(std::move(copy));
                newSelection.push_back(ClipSelection{sel.trackIndex, track.midiClips.size() - 1});
            } else {
                if (sel.clipIndex >= track.clips.size()) {
                    continue;
                }
                ArrangementClip copy = track.clips[sel.clipIndex];
                copy.wiredNode.reset();
                copy.clip.startPositionSeconds += offsetSeconds;
                track.clips.push_back(std::move(copy));
                newSelection.push_back(ClipSelection{sel.trackIndex, track.clips.size() - 1});
            }
            track.dirty = true;
        }

        if (newSelection.empty()) {
            return;
        }
        const std::size_t duplicatedCount = newSelection.size();
        selection.replaceSelectedClips(std::move(newSelection));
        statusMessage = std::to_string(duplicatedCount) + " clip duplicata/e.";
        return;
    }

    if (!projectState.loopEnabled || projectState.loopEndSeconds <= projectState.loopStartSeconds) {
        return;
    }

    const double loopLengthSeconds = projectState.loopEndSeconds - projectState.loopStartSeconds;
    const double loopStartBeats = tempoMap.secondsToBeat(projectState.loopStartSeconds);
    const double loopEndBeats = tempoMap.secondsToBeat(projectState.loopEndSeconds);
    const double loopLengthBeats = loopEndBeats - loopStartBeats;

    std::size_t duplicatedCount = 0;
    for (ArrangementTrack& track : tracks) {
        bool trackChanged = false;

        const std::size_t originalClipCount = track.clips.size();
        for (std::size_t c = 0; c < originalClipCount; ++c) {
            const double startSeconds = track.clips[c].clip.startPositionSeconds;
            if (startSeconds < projectState.loopStartSeconds || startSeconds >= projectState.loopEndSeconds) {
                continue;
            }
            ArrangementClip copy = track.clips[c];
            copy.wiredNode.reset();
            copy.clip.startPositionSeconds += loopLengthSeconds;
            track.clips.push_back(std::move(copy));
            trackChanged = true;
            ++duplicatedCount;
        }

        const std::size_t originalMidiCount = track.midiClips.size();
        for (std::size_t c = 0; c < originalMidiCount; ++c) {
            const double startBeats = track.midiClips[c].clip.startPositionBeats;
            if (startBeats < loopStartBeats || startBeats >= loopEndBeats) {
                continue;
            }
            ArrangementMidiClip copy = track.midiClips[c];
            copy.wiredNode.reset();
            copy.clip.startPositionBeats += loopLengthBeats;
            track.midiClips.push_back(std::move(copy));
            trackChanged = true;
            ++duplicatedCount;
        }

        if (trackChanged) {
            track.dirty = true;
        }
    }

    projectState.loopStartSeconds += loopLengthSeconds;
    projectState.loopEndSeconds += loopLengthSeconds;
    engine.setLoopRegion(projectState.loopStartSeconds, projectState.loopEndSeconds);

    statusMessage = duplicatedCount > 0
                         ? (std::to_string(duplicatedCount) + " clip duplicata/e nella regione di loop successiva.")
                         : "Regione di loop duplicata (nessuna clip al suo interno).";
}

void ClipboardController::clear() {
    clipClipboard_.clear();
    trackClipboard_.clear();
}

}
