#include "gui/arrangement/arrangement_view.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include <imgui.h>

#include "core/project/track.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "gui/arrangement/clip_kind_strategy.hpp"
#include "gui/backend/playback_engine.hpp"
#include "gui/mixer/mixer_view.hpp"

namespace daw::gui::arrangement {

using daw::core::project::TrackKind;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TempoPoint;
using daw::core::tempo::TimeSignaturePoint;
using daw::gui::backend::PlaybackEngine;

ArrangementView::ArrangementView() {
    clipEditorPanels_[static_cast<std::size_t>(TrackKind::Audio)] = makeAudioClipEditorPanel();
    clipEditorPanels_[static_cast<std::size_t>(TrackKind::Midi)] = makeMidiClipEditorPanel();
}

void ArrangementView::drawPanelResizeSplitter(const char* id, float& height, float minHeight, float maxHeight) {
    constexpr float kPanelSplitterHeight = 6.0f;

    ImGui::PushID(id);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;

    ImGui::InvisibleButton("splitter", ImVec2(width, kPanelSplitterHeight));
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    }
    if (ImGui::IsItemActivated()) {
        panelResize_ = PanelResizeState{id, height};
    }
    const bool isDraggingThis = panelResize_.has_value() && panelResize_->panelId == id;
    if (isDraggingThis && ImGui::IsItemActive()) {
        const float deltaY = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).y;
        height = std::clamp(panelResize_->heightAtDragBegin + deltaY, minHeight, maxHeight);
    }
    if (ImGui::IsItemDeactivated()) {
        ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
        panelResize_.reset();
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const bool highlighted = ImGui::IsItemHovered() || isDraggingThis;
    const float midY = cursor.y + kPanelSplitterHeight * 0.5f;
    drawList->AddLine(ImVec2(cursor.x, midY), ImVec2(cursor.x + width, midY),
                       highlighted ? IM_COL32(220, 220, 230, 255) : IM_COL32(90, 90, 100, 255), highlighted ? 2.0f : 1.0f);
    ImGui::PopID();
}

void ArrangementView::draw(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine, TempoMap& tempoMap) {
    constexpr float kMinArrangementBodyHeight = 120.0f;
    constexpr float kMaxArrangementBodyHeight = 900.0f;
    constexpr float kMinClipEditorHeight = 120.0f;
    constexpr float kMaxClipEditorHeight = 800.0f;

    engineWiring_.ensureEngineLoaded(engine, tempoMap, projectState_, statusMessage_);
    drawProjectControls(tracks, engine, tempoMap);
    drawToolbar(tracks, engine, tempoMap);
    ImGui::Separator();
    timeline_.draw(tracks, engine, tempoMap, projectState_, selection_, clipboard_, pixelsPerSecond_,
                    snapToGridEnabled_, arrangementBodyHeight_, statusMessage_);
    drawPanelResizeSplitter("arrangement_body_splitter", arrangementBodyHeight_, kMinArrangementBodyHeight,
                             kMaxArrangementBodyHeight);
    if (selection_.current().has_value()) {
        drawSelectedClipEditor(tracks, engine, tempoMap);
        drawPanelResizeSplitter("clip_editor_splitter", clipEditorHeight_, kMinClipEditorHeight, kMaxClipEditorHeight);
    }
    ImGui::TextUnformatted("Mixer");
    ImGui::BeginChild("arrangement_mixer", ImVec2(0, 0));
    mixerView_.draw(engine);
    ImGui::EndChild();
    engineWiring_.syncDirtyTracks(tracks, engine, statusMessage_);
}

void ArrangementView::resetTransientViewState() {
    selection_.clearAll();
    timeline_.resetDragState();
    lastSyncedSelection_.reset();
    clipboard_.clear();
}

void ArrangementView::drawProjectControls(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                           TempoMap& tempoMap) {
    if (ImGui::Button("Nuovo")) {
        projectIo_.newProject(tracks, engine, tempoMap, projectState_, statusMessage_);
        resetTransientViewState();
    }
    ImGui::SameLine();
    if (ImGui::Button("Apri...")) {
        projectIo_.openProject(tracks, engine, tempoMap, projectState_, statusMessage_);
        resetTransientViewState();
    }
    ImGui::SameLine();
    if (ImGui::Button("Salva")) {
        projectIo_.saveProject(tracks, tempoMap, projectState_, statusMessage_);
    }
    ImGui::SameLine();
    if (ImGui::Button("Salva con nome...")) {
        projectIo_.saveProjectAs(tracks, tempoMap, projectState_, statusMessage_);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", projectState_.currentProjectPath.empty() ? "(non salvato)"
                                                                        : projectState_.currentProjectPath.c_str());
}

void ArrangementView::drawToolbar(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine, TempoMap& tempoMap) {
    if (ImGui::Button("+ Traccia Audio")) {
        ArrangementTrack track;
        track.name = "Audio " + std::to_string(tracks.size() + 1);
        track.kind = TrackKind::Audio;
        tracks.push_back(std::move(track));
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Traccia MIDI")) {
        ArrangementTrack track;
        track.name = "MIDI " + std::to_string(tracks.size() + 1);
        track.kind = TrackKind::Midi;
        tracks.push_back(std::move(track));
    }
    ImGui::SameLine();

    if (ImGui::Button(engine.isPlaying() ? "Stop" : "Play")) {
        if (engine.isPlaying()) {
            engine.stop();
        } else {
            engine.play();
        }
    }
    ImGui::SameLine();

    if (ImGui::Checkbox("Loop", &projectState_.loopEnabled)) {
        engine.setLoopEnabled(projectState_.loopEnabled);
    }
    ImGui::SameLine();

    ImGui::Checkbox("Snap", &snapToGridEnabled_);
    ImGui::SameLine();

    ImGui::SetNextItemWidth(120.0f);
    ImGui::SliderFloat("Zoom", &pixelsPerSecond_, 10.0f, 400.0f, "%.0f px/s");
    ImGui::SameLine();

    float bpm = static_cast<float>(tempoMap.point(0).bpm);
    ImGui::SetNextItemWidth(100.0f);
    if (ImGui::SliderFloat("BPM", &bpm, 40.0f, 220.0f)) {
        const double loopStartBeats = tempoMap.secondsToBeat(projectState_.loopStartSeconds);
        const double loopEndBeats = tempoMap.secondsToBeat(projectState_.loopEndSeconds);
        std::vector<std::vector<double>> clipBeats(tracks.size());
        for (std::size_t t = 0; t < tracks.size(); ++t) {
            clipBeats[t].reserve(tracks[t].clips.size());
            for (const auto& arrangementClip : tracks[t].clips) {
                clipBeats[t].push_back(tempoMap.secondsToBeat(arrangementClip.clip.startPositionSeconds));
            }
        }

        tempoMap.movePoint(0, TempoPoint{tempoMap.point(0).beatPosition, bpm, tempoMap.point(0).curveToNext});

        projectState_.loopStartSeconds = tempoMap.beatToSeconds(loopStartBeats);
        projectState_.loopEndSeconds = tempoMap.beatToSeconds(loopEndBeats);

        engine.setLoopRegion(projectState_.loopStartSeconds, projectState_.loopEndSeconds);
        for (std::size_t t = 0; t < tracks.size(); ++t) {
            for (std::size_t i = 0; i < tracks[t].clips.size(); ++i) {
                tracks[t].clips[i].clip.startPositionSeconds = tempoMap.beatToSeconds(clipBeats[t][i]);
            }

            tracks[t].dirty = true;
        }
    }
    ImGui::SameLine();

    int numerator = static_cast<int>(projectState_.timeSignatureMap.point(0).numerator);
    int denominator = static_cast<int>(projectState_.timeSignatureMap.point(0).denominator);
    bool signatureChanged = false;
    ImGui::SetNextItemWidth(40.0f);
    signatureChanged |= ImGui::InputInt("##sig_num", &numerator, 0, 0);
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::TextUnformatted("/");
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::SetNextItemWidth(40.0f);
    signatureChanged |= ImGui::InputInt("##sig_den", &denominator, 0, 0);
    if (signatureChanged) {
        numerator = std::clamp(numerator, 1, 32);
        denominator = std::clamp(denominator, 1, 32);
        projectState_.timeSignatureMap.movePoint(
            0, TimeSignaturePoint{0, static_cast<std::uint32_t>(numerator), static_cast<std::uint32_t>(denominator)});
    }
    ImGui::SameLine();

    if (engine.isLoaded()) {
        ImGui::Text("%.2fs", static_cast<double>(engine.playheadFrames()) / engine.sampleRate());
    }

    ImGui::TextWrapped("%s", statusMessage_.c_str());
    ImGui::TextDisabled(
        "Ctrl+click su una clip per selezionarne piu' di una, o spunta le caselle delle tracce; Ctrl+C / Ctrl+V "
        "copia e incolla alla posizione della playhead.");
    ImGui::TextDisabled(
        "Trascina sulla barra sopra il righello per definire la regione di loop; trascina i bordi per "
        "ridimensionarla, il centro per spostarla, click destro per cancellarla.");
}

void ArrangementView::drawSelectedClipEditor(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                              const TempoMap& tempoMap) {
    const auto current = selection_.current();
    if (!current.has_value() || current->trackIndex >= tracks.size()) {
        selection_.setCurrent(std::nullopt);
        return;
    }
    ArrangementTrack& track = tracks[current->trackIndex];
    const auto& strategy = clipKindStrategy(track.kind);
    if (current->clipIndex >= strategy.clipCount(track)) {
        selection_.setCurrent(std::nullopt);
        return;
    }

    const bool selectionChanged = lastSyncedSelection_ != current;
    lastSyncedSelection_ = current;

    ImGui::BeginChild("clip_editor", ImVec2(0, clipEditorHeight_), true);
    const bool closeRequested = ImGui::SmallButton("Chiudi");
    ImGui::SameLine();

    IClipEditorPanel& panel = *clipEditorPanels_[static_cast<std::size_t>(track.kind)];
    if (panel.draw(track, current->clipIndex, selectionChanged, engine, tempoMap, projectState_)) {
        track.dirty = true;
    }

    ImGui::EndChild();

    if (closeRequested) {
        selection_.setCurrent(std::nullopt);
    }
}

}
