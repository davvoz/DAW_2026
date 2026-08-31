#include "gui/arrangement/project_io_controller.hpp"

#include <utility>

#include "core/project/project.hpp"
#include "core/tempo/tempo_map.hpp"
#include "gui/arrangement/utf8_path.hpp"
#include "gui/backend/playback_engine.hpp"
#include "gui/common/win32_file_dialog.hpp"
#include "gui/project/project_file.hpp"

namespace daw::gui::arrangement {

using daw::core::project::Project;
using daw::core::tempo::TempoMap;
using daw::gui::backend::PlaybackEngine;

void ProjectIoController::resetEngineForCurrentTracks(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                                        const TempoMap& tempoMap, const ProjectState& state,
                                                        std::string& statusMessage) {
    // PlaybackEngine::loadProject() tears down and rebuilds AudioEngine/Mixer/device wholesale
    // (not just graph connections), which is exactly what's needed here: it applies the new
    // TempoMap/TimeSignatureMap (they're only ever picked up when the engine is (re)built, not
    // through any incremental path), it discards every mixer channel/node/rendered clip buffer
    // from whatever was loaded before instead of leaking them, and it resets the graph's fixed
    // node budget. Loading with an empty track list mirrors ensureEngineLoaded()'s initial call.
    const Project empty{.name = "Arrangement", .tracks = {}};
    if (!engine.loadProject(empty, tempoMap, state.timeSignatureMap)) {
        statusMessage = "Errore: " + engine.lastError();
    }
    engine.setLoopEnabled(state.loopEnabled);
    engine.setLoopRegion(state.loopStartSeconds, state.loopEndSeconds);

    for (ArrangementTrack& track : tracks) {
        track.wiredChannel.reset();
        track.dirty = true;
        for (ArrangementClip& clip : track.clips) {
            clip.wiredNode.reset();
        }
        for (ArrangementMidiClip& clip : track.midiClips) {
            clip.wiredNode.reset();
        }
    }
}

void ProjectIoController::newProject(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                      TempoMap& tempoMap, ProjectState& state, std::string& statusMessage) {
    tracks.clear();
    tempoMap = TempoMap{};
    state = ProjectState{};

    resetEngineForCurrentTracks(tracks, engine, tempoMap, state, statusMessage);
    statusMessage = "Nuovo progetto.";
}

void ProjectIoController::openProject(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                       TempoMap& tempoMap, ProjectState& state, std::string& statusMessage) {
    const std::string path = daw::gui::common::openProjectFileDialog();
    if (path.empty()) {
        return;
    }

    daw::gui::project::ProjectData data;
    const auto result = daw::gui::project::loadProjectFile(path, data);
    if (!result.success) {
        statusMessage = "Errore apertura progetto: " + result.errorMessage;
        return;
    }

    tracks = std::move(data.tracks);
    tempoMap = data.tempoMap;
    state.timeSignatureMap = data.timeSignatureMap;
    state.loopEnabled = data.loopEnabled;
    state.loopStartSeconds = data.loopStartSeconds;
    state.loopEndSeconds = data.loopEndSeconds;
    state.swingPercent = data.swingPercent;
    state.currentProjectPath = path;

    resetEngineForCurrentTracks(tracks, engine, tempoMap, state, statusMessage);

    statusMessage = "Progetto aperto: " + path;
    if (!result.warnings.empty()) {
        statusMessage += " -- " + std::to_string(result.warnings.size()) + " avviso/i (" + result.warnings.front() +
                          (result.warnings.size() > 1 ? "; ..." : "") + ")";
    }
}

void ProjectIoController::saveProject(const std::vector<ArrangementTrack>& tracks, const TempoMap& tempoMap,
                                       ProjectState& state, std::string& statusMessage) {
    if (state.currentProjectPath.empty()) {
        saveProjectAs(tracks, tempoMap, state, statusMessage);
        return;
    }

    daw::gui::project::ProjectData data;
    data.name = utf8PathStem(state.currentProjectPath);
    data.tracks = tracks;
    data.tempoMap = tempoMap;
    data.timeSignatureMap = state.timeSignatureMap;
    data.loopEnabled = state.loopEnabled;
    data.loopStartSeconds = state.loopStartSeconds;
    data.loopEndSeconds = state.loopEndSeconds;
    data.swingPercent = state.swingPercent;

    const auto result = daw::gui::project::saveProjectFile(state.currentProjectPath, data);
    statusMessage = result.success ? ("Progetto salvato: " + state.currentProjectPath)
                                    : ("Errore salvataggio: " + result.errorMessage);
}

void ProjectIoController::saveProjectAs(const std::vector<ArrangementTrack>& tracks, const TempoMap& tempoMap,
                                         ProjectState& state, std::string& statusMessage) {
    const std::string path = daw::gui::common::saveProjectFileDialog();
    if (path.empty()) {
        return;
    }
    state.currentProjectPath = path;
    saveProject(tracks, tempoMap, state, statusMessage);
}

}
