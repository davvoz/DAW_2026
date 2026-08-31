#pragma once

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "gui/arrangement/arrangement_types.hpp"
#include "gui/arrangement/clip_editor_panel.hpp"
#include "gui/arrangement/clipboard_controller.hpp"
#include "gui/arrangement/engine_wiring_service.hpp"
#include "gui/arrangement/project_io_controller.hpp"
#include "gui/arrangement/project_state.hpp"
#include "gui/arrangement/selection_model.hpp"
#include "gui/arrangement/timeline_view.hpp"
#include "gui/mixer/mixer_view.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::core::tempo {
class TempoMap;
}

namespace daw::gui::arrangement {

// Composition root for the arrangement editor: owns one collaborator per concern (project I/O,
// engine wiring, clipboard, selection, timeline rendering, per-kind clip editor panels) and
// wires them together each frame. Kept deliberately thin -- the logic that used to live directly
// in this class (drag/trim math, audio-vs-MIDI dispatch, copy/paste/duplicate, project I/O,
// engine sync) now lives in the collaborator that owns it.
class ArrangementView {
public:
    ArrangementView();

    void draw(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
              daw::core::tempo::TempoMap& tempoMap);

private:
    void drawProjectControls(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                              daw::core::tempo::TempoMap& tempoMap);
    void drawToolbar(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                      daw::core::tempo::TempoMap& tempoMap);
    void drawSelectedClipEditor(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                                 const daw::core::tempo::TempoMap& tempoMap);

    // Clears every piece of transient view state that could otherwise outlive a project switch:
    // selection, drag/marquee state, and clipboards. Without this, e.g. warp marker edits made
    // against a clip in the previous project could be associated with a clip at the same
    // selection index in the newly loaded one (resetting lastSyncedSelection_ is what makes the
    // audio/MIDI clip editor panels notice the underlying project changed and refresh their
    // per-clip buffers next time they draw).
    void resetTransientViewState();

    void drawPanelResizeSplitter(const char* id, float& height, float minHeight, float maxHeight);

    ProjectIoController projectIo_;
    EngineWiringService engineWiring_;
    ClipboardController clipboard_;
    SelectionModel selection_;
    TimelineView timeline_;
    std::array<std::unique_ptr<IClipEditorPanel>, 2> clipEditorPanels_;
    daw::gui::mixer::MixerView mixerView_;

    ProjectState projectState_;
    std::string statusMessage_{"Pronto."};

    float pixelsPerSecond_{80.0f};
    bool snapToGridEnabled_{true};

    std::optional<ClipSelection> lastSyncedSelection_;

    float arrangementBodyHeight_{380.0f};
    float clipEditorHeight_{320.0f};

    struct PanelResizeState {
        std::string panelId;
        float heightAtDragBegin{0.0f};
    };
    std::optional<PanelResizeState> panelResize_;
};

}
