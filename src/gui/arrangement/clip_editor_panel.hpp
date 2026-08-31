#pragma once

#include <cstddef>
#include <memory>

#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/arrangement_types.hpp"
#include "gui/arrangement/project_state.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::arrangement {

// Renders the detail editor for one selected clip. AudioClipEditorPanel and MidiClipEditorPanel
// each own the view state (waveform/warp-marker buffers, piano roll/inspector) that used to be
// always-present ArrangementView fields even though only one kind is ever live at a time --
// picking between them is a lookup by TrackKind, the same "mapping instead of if/else" pattern
// clipKindStrategy() uses.
class IClipEditorPanel {
public:
    virtual ~IClipEditorPanel() = default;

    // Draws the editor body for the clip at `clipIndex` in `track`. Returns true if the clip's
    // data changed this frame, so the caller can mark the owning track dirty.
    virtual bool draw(ArrangementTrack& track, std::size_t clipIndex, bool selectionChanged,
                       daw::gui::backend::PlaybackEngine& engine, const daw::core::tempo::TempoMap& tempoMap,
                       ProjectState& projectState) = 0;
};

[[nodiscard]] std::unique_ptr<IClipEditorPanel> makeAudioClipEditorPanel();
[[nodiscard]] std::unique_ptr<IClipEditorPanel> makeMidiClipEditorPanel();

}
