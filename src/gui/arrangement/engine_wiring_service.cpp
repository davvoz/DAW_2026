#include "gui/arrangement/engine_wiring_service.hpp"

#include <imgui.h>

#include "core/project/project.hpp"
#include "gui/arrangement/clip_kind_strategy.hpp"
#include "gui/backend/playback_engine.hpp"

namespace daw::gui::arrangement {

using daw::core::project::Project;
using daw::core::tempo::TempoMap;
using daw::gui::backend::PlaybackEngine;

void EngineWiringService::ensureEngineLoaded(PlaybackEngine& engine, const TempoMap& tempoMap,
                                              const ProjectState& state, std::string& statusMessage) {
    if (engine.isLoaded()) {
        return;
    }

    const Project empty{.name = "Arrangement", .tracks = {}};
    if (engine.loadProject(empty, tempoMap, state.timeSignatureMap)) {
        engine.setLoopRegion(state.loopStartSeconds, state.loopEndSeconds);
        engine.setLoopEnabled(state.loopEnabled);
    } else {
        statusMessage = "Errore: " + engine.lastError();
    }
}

void EngineWiringService::syncDirtyTracks(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                           std::string& statusMessage) {
    const double now = ImGui::GetTime();
    if (now - lastSyncSeconds_ < kSyncThrottleSeconds) {
        return;
    }
    bool anySynced = false;
    for (ArrangementTrack& track : tracks) {
        if (!track.dirty) {
            continue;
        }
        if (!track.wiredChannel.has_value()) {
            track.wiredChannel = engine.addTrack(track.kind, track.numChannels, track.name);
        }

        const auto& strategy = clipKindStrategy(track.kind);
        const std::size_t clipCount = strategy.clipCount(track);
        for (std::size_t i = 0; i < clipCount; ++i) {
            if (const auto wired = strategy.wiredNode(track, i); wired.has_value()) {
                engine.removeClipNode(*track.wiredChannel, *wired);
                strategy.clearWiredNode(track, i);
            }
            if (const auto node = strategy.wireClip(track, i, engine); node.has_value()) {
                strategy.setWiredNode(track, i, *node);
            }
        }
        track.dirty = false;
        anySynced = true;
    }
    if (!anySynced) {
        return;
    }
    lastSyncSeconds_ = now;
    if (engine.commitGraphChanges()) {
        statusMessage = "Sincronizzato.";
    } else {
        statusMessage = "Errore: " + engine.lastError();
    }
}

}
