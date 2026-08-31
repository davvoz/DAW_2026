#pragma once

#include <string>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/arrangement_types.hpp"
#include "gui/arrangement/project_state.hpp"
#include "gui/arrangement/selection_model.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::arrangement {

// Owns the clip/track clipboard and every copy/paste/duplicate operation that used to be spread
// across ArrangementView::pasteClipboard, ::duplicateSelection, and the Ctrl+C handler inline in
// drawTimeline.
class ClipboardController {
public:
    void copySelection(const std::vector<ArrangementTrack>& tracks, const SelectionModel& selection,
                        std::string& statusMessage);

    void paste(std::vector<ArrangementTrack>& tracks, const daw::gui::backend::PlaybackEngine& engine,
               const daw::core::tempo::TempoMap& tempoMap, SelectionModel& selection, std::string& statusMessage);

    // Selection-based duplicate if there's a clip selection, else loop-region duplicate.
    void duplicateSelection(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                             const daw::core::tempo::TempoMap& tempoMap, SelectionModel& selection,
                             ProjectState& projectState, std::string& statusMessage);

    [[nodiscard]] bool hasContent() const noexcept { return !clipClipboard_.empty() || !trackClipboard_.empty(); }

    void clear();

private:
    struct ClipboardEntry {
        bool isMidi{false};
        std::size_t sourceTrackIndex{0};
        double relativeOffsetSeconds{0.0};
        double relativeOffsetBeats{0.0};
        ArrangementClip audioClip;
        ArrangementMidiClip midiClip;
    };

    std::vector<ClipboardEntry> clipClipboard_;
    std::vector<ArrangementTrack> trackClipboard_;
};

}
