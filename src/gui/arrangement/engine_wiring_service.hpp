#pragma once

#include <string>
#include <vector>

#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/arrangement_types.hpp"
#include "gui/arrangement/project_state.hpp"

namespace daw::gui::backend {
class PlaybackEngine;
}

namespace daw::gui::arrangement {

// Keeps the PlaybackEngine graph in sync with the arrangement's tracks/clips: makes sure the
// engine has a loaded (possibly empty) project, and periodically re-wires whichever tracks have
// been marked dirty since the last sync.
class EngineWiringService {
public:
    void ensureEngineLoaded(daw::gui::backend::PlaybackEngine& engine, const daw::core::tempo::TempoMap& tempoMap,
                             const ProjectState& state, std::string& statusMessage);

    void syncDirtyTracks(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                          std::string& statusMessage);

private:
    static constexpr double kSyncThrottleSeconds = 0.15;
    double lastSyncSeconds_{-1000.0};
};

}
