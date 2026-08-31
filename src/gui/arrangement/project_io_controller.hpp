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

// New/open/save/save-as and the full engine (re)build they require. Extracted from
// ArrangementView so project I/O -- a concern entirely orthogonal to drawing a timeline -- can
// be read, tested, and changed on its own.
class ProjectIoController {
public:
    void newProject(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                     daw::core::tempo::TempoMap& tempoMap, ProjectState& state, std::string& statusMessage);
    void openProject(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                      daw::core::tempo::TempoMap& tempoMap, ProjectState& state, std::string& statusMessage);
    void saveProject(const std::vector<ArrangementTrack>& tracks, const daw::core::tempo::TempoMap& tempoMap,
                      ProjectState& state, std::string& statusMessage);
    void saveProjectAs(const std::vector<ArrangementTrack>& tracks, const daw::core::tempo::TempoMap& tempoMap,
                        ProjectState& state, std::string& statusMessage);

    // Fully tears down and rebuilds the audio engine (AudioEngine/Mixer/device, not just the
    // graph connections) for the vector of tracks as it stands right now, then marks every track
    // dirty so the ordinary syncDirtyTracks() path re-wires them next frame. Used by New/Open
    // instead of disconnecting tracks one by one: MixerChannelId/NodeId handles from a previous
    // project must never be reused, and this is also how a freshly loaded TempoMap/TimeSignatureMap
    // actually reaches the engine (PlaybackEngine only applies them when the engine is (re)built).
    void resetEngineForCurrentTracks(std::vector<ArrangementTrack>& tracks, daw::gui::backend::PlaybackEngine& engine,
                                      const daw::core::tempo::TempoMap& tempoMap, const ProjectState& state,
                                      std::string& statusMessage);
};

}
