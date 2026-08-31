#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/arrangement_types.hpp"
#include "gui/arrangement/clip_kind_strategy.hpp"
#include "gui/arrangement/clipboard_controller.hpp"
#include "gui/arrangement/project_state.hpp"
#include "gui/arrangement/selection_model.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::arrangement {

// Renders the ruler, loop strip, track headers/lanes and clips, and owns clip-drag / loop-drag
// interaction state. The audio and MIDI render+drag loops that used to be two ~130-line
// near-identical copies in ArrangementView::drawTimeline are unified here into one loop driven
// by IClipKindStrategy.
class TimelineView {
public:
    void draw(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
              const daw::core::tempo::TempoMap& tempoMap, ProjectState& projectState, SelectionModel& selection,
              ClipboardController& clipboard, float pixelsPerSecond, bool snapEnabled, float bodyHeight,
              std::string& statusMessage);

    void resetDragState();

private:
    struct DragState {
        std::size_t trackIndex{0};
        std::size_t clipIndex{0};
        enum class Mode { Move, TrimStart, TrimEnd };
        Mode mode{Mode::Move};
        DragBeginSnapshot begin;
    };
    std::optional<DragState> drag_;

    struct LoopDragState {
        enum class Mode { Create, Move, ResizeStart, ResizeEnd };
        Mode mode{Mode::Create};

        double startSecondsAtDragBegin{0.0};
        double endSecondsAtDragBegin{0.0};

        double anchorSeconds{0.0};
    };
    std::optional<LoopDragState> loopDrag_;
};

}
