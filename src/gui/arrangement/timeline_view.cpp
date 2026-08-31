#include "gui/arrangement/timeline_view.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <span>
#include <utility>

#include <imgui.h>

#include "core/project/track.hpp"
#include "gui/arrangement/grid_snap.hpp"
#include "gui/arrangement/utf8_path.hpp"
#include "gui/backend/playback_engine.hpp"
#include "gui/common/synthetic_tone.hpp"
#include "gui/common/win32_file_dialog.hpp"
#include "gui/waveform_editor/waveform_columns.hpp"
#include "infrastructure/filesystem/wav_file.hpp"

namespace daw::gui::arrangement {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::plugin_host::PluginDescriptor;
using daw::core::project::TrackKind;
using daw::core::tempo::TempoMap;
using daw::gui::backend::PlaybackEngine;

namespace {

constexpr float kHeaderWidth = 180.0f;
constexpr float kRulerHeight = 24.0f;
constexpr float kLoopStripHeight = 14.0f;
constexpr float kTrackLaneHeight = 64.0f;
constexpr float kClipMargin = 3.0f;
constexpr double kDefaultToneFrequencyHz = 440.0;
constexpr float kDefaultToneDurationSeconds = 2.0f;
constexpr double kMinTimelineSeconds = 30.0;
constexpr float kDragClickThresholdPixels = 2.0f;
constexpr float kEdgeHandleWidthPixels = 6.0f;
constexpr double kMinLoopLengthSeconds = 0.1;
constexpr std::int64_t kMaxRulerBars = 4000;

void drawMiniWaveform(ImDrawList* drawList, const AudioClip& clip, ImVec2 clipMin, ImVec2 clipMax) {
    if (!clip.source || clip.source->channels.empty() || clip.source->sampleRate <= 0.0) {
        return;
    }
    const auto& samples = clip.source->channels[0];
    const auto totalFrames = samples.size();
    const auto startFrame = static_cast<std::size_t>(
        std::clamp(clip.sourceOffsetSeconds, 0.0, static_cast<double>(totalFrames) / clip.source->sampleRate) *
        clip.source->sampleRate);
    if (startFrame >= totalFrames) {
        return;
    }
    const double durationSeconds = clipDurationSeconds(clip);
    const auto frameCount =
        std::min(static_cast<std::size_t>(durationSeconds * clip.source->sampleRate), totalFrames - startFrame);
    if (frameCount == 0) {
        return;
    }

    const int pixelWidth = static_cast<int>(std::max(1.0f, clipMax.x - clipMin.x));
    const auto columns = daw::gui::waveform_editor::computeWaveformColumns(
        std::span<const float>(samples.data() + startFrame, frameCount), pixelWidth);

    const float midY = (clipMin.y + clipMax.y) * 0.5f;
    const float halfHeight = (clipMax.y - clipMin.y) * 0.42f;
    for (std::size_t px = 0; px < columns.size(); ++px) {
        const auto& column = columns[px];
        if (!column.hasSamples) {
            continue;
        }
        const float x = clipMin.x + static_cast<float>(px);
        drawList->AddLine(ImVec2(x, midY - column.maxSample * halfHeight), ImVec2(x, midY - column.minSample * halfHeight),
                           IM_COL32(230, 235, 245, 210));
    }
}

ArrangementClip makeClipFromFile(const std::string& path, double startPositionSeconds) {
    ArrangementClip result;
    auto buffer = std::make_shared<AudioSampleBuffer>();
    std::string loadError;
    if (daw::infrastructure::filesystem::loadWavFile(path, *buffer, loadError)) {
        result.clip.source = buffer;
        result.label = utf8PathStem(path);
        result.sourcePath = path;
    } else {
        result.label = "Errore: " + loadError;
    }
    result.clip.startPositionSeconds = startPositionSeconds;
    return result;
}

ArrangementClip makeToneClip(double startPositionSeconds) {
    ArrangementClip result;
    result.clip.source =
        daw::gui::common::makeSineToneBuffer(static_cast<float>(kDefaultToneFrequencyHz), kDefaultToneDurationSeconds,
                                              44100.0);
    result.clip.startPositionSeconds = startPositionSeconds;
    result.label = "Tono " + std::to_string(static_cast<int>(kDefaultToneFrequencyHz)) + "Hz";
    return result;
}

}  // namespace

void TimelineView::resetDragState() {
    drag_.reset();
    loopDrag_.reset();
}

void TimelineView::draw(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine, const TempoMap& tempoMap,
                         ProjectState& projectState, SelectionModel& selection, ClipboardController& clipboard,
                         float pixelsPerSecond, bool snapEnabled, float bodyHeightPanel, std::string& statusMessage) {
    const SnapContext snap{tempoMap, projectState.timeSignatureMap, snapEnabled};

    const float bodyHeight =
        kTrackLaneHeight * static_cast<float>(std::max<std::size_t>(tracks.size(), 1)) + kRulerHeight + kLoopStripHeight;
    ImGui::BeginChild("arrangement_body", ImVec2(0, bodyHeightPanel), true);

    // ---- Track headers -----------------------------------------------------------------
    ImGui::BeginChild("arrangement_headers", ImVec2(kHeaderWidth, bodyHeight), false);
    ImGui::Dummy(ImVec2(0, kRulerHeight + kLoopStripHeight));

    std::optional<std::size_t> trackToRemove;
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        ArrangementTrack& track = tracks[t];
        ImGui::PushID(static_cast<int>(t));
        ImGui::BeginChild("header", ImVec2(0, kTrackLaneHeight), false);

        bool isTrackSelected = selection.isTrackSelected(t);
        if (ImGui::Checkbox("##select_track", &isTrackSelected)) {
            selection.toggleTrack(t);
        }
        ImGui::SameLine();

        char nameBuffer[128];
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", track.name.c_str());
        ImGui::SetNextItemWidth(kHeaderWidth - 16.0f);
        if (ImGui::InputText("##name", nameBuffer, sizeof(nameBuffer))) {
            track.name = nameBuffer;
        }
        ImGui::TextDisabled("%s", track.kind == TrackKind::Audio ? "Audio" : "MIDI");
        ImGui::SameLine();

        if (track.kind == TrackKind::Audio) {
            if (ImGui::SmallButton("+WAV")) {
                const std::string path = daw::gui::common::openWavFileDialog();
                if (!path.empty()) {
                    const double lastEnd = track.clips.empty() ? 0.0
                                                                 : track.clips.back().clip.startPositionSeconds +
                                                                       clipDurationSeconds(track.clips.back().clip);
                    track.clips.push_back(makeClipFromFile(path, lastEnd));
                    track.dirty = true;
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("+Tono")) {
                const double lastEnd = track.clips.empty() ? 0.0
                                                             : track.clips.back().clip.startPositionSeconds +
                                                                   clipDurationSeconds(track.clips.back().clip);
                track.clips.push_back(makeToneClip(lastEnd));
                track.dirty = true;
            }
        } else {
            if (ImGui::SmallButton("+Clip")) {
                const double lastEnd = track.midiClips.empty()
                                            ? 0.0
                                            : track.midiClips.back().clip.startPositionBeats +
                                                  midiClipDurationBeats(track.midiClips.back().clip);
                ArrangementMidiClip newClip;
                newClip.clip.name = "Clip " + std::to_string(track.midiClips.size() + 1);
                newClip.clip.startPositionBeats = lastEnd;
                track.midiClips.push_back(std::move(newClip));
                track.dirty = true;
            }
            ImGui::SameLine();
            const std::string instrumentLabel =
                "Strumento: " + (track.instrument.has_value() ? track.instrument->name : std::string("integrato"));
            if (ImGui::SmallButton(instrumentLabel.c_str())) {
                ImGui::OpenPopup("SelectInstrumentPopup");
            }
            if (ImGui::BeginPopup("SelectInstrumentPopup")) {
                if (ImGui::Selectable("Sintetizzatore integrato")) {
                    track.instrument.reset();
                    track.dirty = true;
                }
                const auto available = engine.availablePlugins();
                if (available.empty()) {
                    ImGui::TextUnformatted("Nessun plugin trovato.");
                }
                for (const PluginDescriptor& descriptor : available) {
                    if (ImGui::Selectable(descriptor.name.c_str())) {
                        track.instrument = descriptor;
                        track.dirty = true;
                    }
                }
                ImGui::EndPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) {
            trackToRemove = t;
        }

        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // ---- Timeline canvas ----------------------------------------------------------------
    ImGui::BeginChild("arrangement_timeline", ImVec2(0, bodyHeight), false, ImGuiWindowFlags_HorizontalScrollbar);

    double contentDurationSeconds = kMinTimelineSeconds;
    for (const auto& track : tracks) {
        const auto& strategy = clipKindStrategy(track.kind);
        const std::size_t count = strategy.clipCount(track);
        for (std::size_t i = 0; i < count; ++i) {
            contentDurationSeconds = std::max(
                contentDurationSeconds,
                strategy.startSeconds(track, i, tempoMap) + strategy.durationSeconds(track, i, tempoMap) + 5.0);
        }
    }
    const float contentWidth = static_cast<float>(contentDurationSeconds) * pixelsPerSecond;

    const ImVec2 originScreen = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float rulerTopY = originScreen.y + kLoopStripHeight;

    // ---- Loop strip -----------------------------------------------------------------------
    {
        const bool loopRegionValid = projectState.loopEndSeconds > projectState.loopStartSeconds;
        ImGui::SetCursorScreenPos(originScreen);
        ImGui::InvisibleButton("loop_strip", ImVec2(contentWidth, kLoopStripHeight));
        const float loopStripMouseX = ImGui::GetIO().MousePos.x - originScreen.x;

        if (ImGui::IsItemActivated()) {
            const float loopStartX = static_cast<float>(projectState.loopStartSeconds) * pixelsPerSecond;
            const float loopEndX = static_cast<float>(projectState.loopEndSeconds) * pixelsPerSecond;
            LoopDragState state;
            state.startSecondsAtDragBegin = projectState.loopStartSeconds;
            state.endSecondsAtDragBegin = projectState.loopEndSeconds;
            if (loopRegionValid && std::abs(loopStripMouseX - loopStartX) <= kEdgeHandleWidthPixels) {
                state.mode = LoopDragState::Mode::ResizeStart;
            } else if (loopRegionValid && std::abs(loopStripMouseX - loopEndX) <= kEdgeHandleWidthPixels) {
                state.mode = LoopDragState::Mode::ResizeEnd;
            } else if (loopRegionValid && loopStripMouseX > loopStartX && loopStripMouseX < loopEndX) {
                state.mode = LoopDragState::Mode::Move;
            } else {
                state.mode = LoopDragState::Mode::Create;
                state.anchorSeconds =
                    snapSecondsToGrid(std::max(0.0, static_cast<double>(loopStripMouseX) / pixelsPerSecond), snap);
            }
            loopDrag_ = state;
        }
        if (loopDrag_.has_value() && ImGui::IsItemActive()) {
            const double deltaSeconds =
                static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) / pixelsPerSecond;
            switch (loopDrag_->mode) {
                case LoopDragState::Mode::Create: {
                    const double seconds =
                        snapSecondsToGrid(std::max(0.0, static_cast<double>(loopStripMouseX) / pixelsPerSecond), snap);
                    projectState.loopStartSeconds = std::min(loopDrag_->anchorSeconds, seconds);
                    projectState.loopEndSeconds = std::max(loopDrag_->anchorSeconds, seconds);
                    break;
                }
                case LoopDragState::Mode::Move: {
                    const double length = loopDrag_->endSecondsAtDragBegin - loopDrag_->startSecondsAtDragBegin;
                    projectState.loopStartSeconds =
                        std::max(0.0, snapSecondsToGrid(loopDrag_->startSecondsAtDragBegin + deltaSeconds, snap));
                    projectState.loopEndSeconds = projectState.loopStartSeconds + length;
                    break;
                }
                case LoopDragState::Mode::ResizeStart: {
                    const double maxStart = loopDrag_->endSecondsAtDragBegin - kMinLoopLengthSeconds;
                    projectState.loopStartSeconds = std::clamp(
                        snapSecondsToGrid(loopDrag_->startSecondsAtDragBegin + deltaSeconds, snap), 0.0, maxStart);
                    break;
                }
                case LoopDragState::Mode::ResizeEnd: {
                    const double minEnd = loopDrag_->startSecondsAtDragBegin + kMinLoopLengthSeconds;
                    projectState.loopEndSeconds = std::max(
                        snapSecondsToGrid(loopDrag_->endSecondsAtDragBegin + deltaSeconds, snap), minEnd);
                    break;
                }
            }
            engine.setLoopRegion(projectState.loopStartSeconds, projectState.loopEndSeconds);
        }
        if (ImGui::IsItemDeactivated()) {
            ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
            loopDrag_.reset();
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            projectState.loopStartSeconds = 0.0;
            projectState.loopEndSeconds = 0.0;
            engine.setLoopRegion(projectState.loopStartSeconds, projectState.loopEndSeconds);
        }

        drawList->AddRectFilled(originScreen, ImVec2(originScreen.x + contentWidth, originScreen.y + kLoopStripHeight),
                                 IM_COL32(45, 45, 50, 255));
        if (loopRegionValid) {
            const float regionX0 = originScreen.x + static_cast<float>(projectState.loopStartSeconds) * pixelsPerSecond;
            const float regionX1 = originScreen.x + static_cast<float>(projectState.loopEndSeconds) * pixelsPerSecond;
            drawList->AddRectFilled(ImVec2(regionX0, originScreen.y), ImVec2(regionX1, originScreen.y + kLoopStripHeight),
                                     projectState.loopEnabled ? IM_COL32(255, 210, 80, 235) : IM_COL32(140, 140, 150, 200));
        }
    }

    // ---- Ruler ------------------------------------------------------------------------------
    ImGui::SetCursorScreenPos(ImVec2(originScreen.x, rulerTopY));
    ImGui::InvisibleButton("ruler", ImVec2(contentWidth, kRulerHeight));
    if (ImGui::IsItemActive() && engine.isLoaded()) {
        const float localX = ImGui::GetIO().MousePos.x - originScreen.x;
        engine.seek(snapSecondsToGrid(std::max(0.0, static_cast<double>(localX) / pixelsPerSecond), snap));
    }
    drawList->AddRectFilled(ImVec2(originScreen.x, rulerTopY), ImVec2(originScreen.x + contentWidth, rulerTopY + kRulerHeight),
                             IM_COL32(50, 50, 55, 255));

    for (std::int64_t bar = 0; bar < kMaxRulerBars; ++bar) {
        const double barStartBeat = projectState.timeSignatureMap.musicalPositionToBeat({bar, 0, 0});
        const double barStartSeconds = tempoMap.beatToSeconds(barStartBeat);
        if (barStartSeconds > contentDurationSeconds) {
            break;
        }
        const float barX = originScreen.x + static_cast<float>(barStartSeconds) * pixelsPerSecond;
        drawList->AddLine(ImVec2(barX, rulerTopY + 4.0f), ImVec2(barX, rulerTopY + kRulerHeight),
                           IM_COL32(190, 190, 200, 255));
        char label[16];
        std::snprintf(label, sizeof(label), "%lld", static_cast<long long>(bar + 1));
        drawList->AddText(ImVec2(barX + 2.0f, rulerTopY + 2.0f), IM_COL32(210, 210, 215, 255), label);

        const double nextBarStartBeat = projectState.timeSignatureMap.musicalPositionToBeat({bar + 1, 0, 0});
        const double beatsInThisBar = nextBarStartBeat - barStartBeat;
        const double nextBarStartSeconds = tempoMap.beatToSeconds(nextBarStartBeat);
        const double pixelsPerBeat =
            beatsInThisBar > 0.0 ? (nextBarStartSeconds - barStartSeconds) * pixelsPerSecond / beatsInThisBar : 0.0;
        if (pixelsPerBeat > 14.0) {
            for (double beat = 1.0; beat < beatsInThisBar - 1e-9; beat += 1.0) {
                const double beatSeconds = tempoMap.beatToSeconds(barStartBeat + beat);
                const float beatX = originScreen.x + static_cast<float>(beatSeconds) * pixelsPerSecond;
                drawList->AddLine(ImVec2(beatX, rulerTopY + 14.0f), ImVec2(beatX, rulerTopY + kRulerHeight),
                                   IM_COL32(130, 130, 140, 255));
            }
        }
    }

    // ---- Track lanes and clips --------------------------------------------------------------
    std::optional<std::pair<std::size_t, std::size_t>> clipToRemove;
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        ArrangementTrack& track = tracks[t];
        const ImVec2 laneOrigin(originScreen.x, rulerTopY + kRulerHeight + static_cast<float>(t) * kTrackLaneHeight);
        ImGui::SetCursorScreenPos(laneOrigin);
        ImGui::PushID(static_cast<int>(1000 + t));

        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("lane", ImVec2(contentWidth, kTrackLaneHeight));
        const bool laneDoubleClicked = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        drawList->AddRectFilled(laneOrigin, ImVec2(laneOrigin.x + contentWidth, laneOrigin.y + kTrackLaneHeight),
                                 (t % 2 == 0) ? IM_COL32(38, 38, 42, 255) : IM_COL32(33, 33, 37, 255));

        if (ImGui::IsItemActivated()) {
            const ImVec2 mousePos = ImGui::GetIO().MousePos;
            selection.beginMarquee(mousePos.x, mousePos.y, ImGui::GetIO().KeyCtrl);
        }
        if (selection.isMarqueeActive() && ImGui::IsItemActive()) {
            const ImVec2 mousePos = ImGui::GetIO().MousePos;
            std::vector<std::pair<ClipSelection, ScreenRect>> candidates;
            for (std::size_t ot = 0; ot < tracks.size(); ++ot) {
                const float otherLaneTop = rulerTopY + kRulerHeight + static_cast<float>(ot) * kTrackLaneHeight;
                const float otherLaneBottom = otherLaneTop + kTrackLaneHeight;
                const ArrangementTrack& otherTrack = tracks[ot];
                const auto& otherStrategy = clipKindStrategy(otherTrack.kind);
                const std::size_t otherCount = otherStrategy.clipCount(otherTrack);
                for (std::size_t oc = 0; oc < otherCount; ++oc) {
                    const double oStart = otherStrategy.startSeconds(otherTrack, oc, tempoMap);
                    const double oDuration = otherStrategy.durationSeconds(otherTrack, oc, tempoMap);
                    const float oClipX = originScreen.x + static_cast<float>(oStart) * pixelsPerSecond;
                    const float oClipWidth = static_cast<float>(std::max(4.0, oDuration * pixelsPerSecond));
                    candidates.push_back({ClipSelection{ot, oc},
                                           ScreenRect{oClipX, otherLaneTop, oClipX + oClipWidth, otherLaneBottom}});
                }
            }
            selection.updateMarquee(mousePos.x, mousePos.y, candidates);
        }
        if (ImGui::IsItemDeactivated()) {
            selection.endMarquee();
        }

        if (laneDoubleClicked) {
            const float localX = ImGui::GetIO().MousePos.x - laneOrigin.x;
            const double clickedSeconds =
                snapSecondsToGrid(std::max(0.0, static_cast<double>(localX) / pixelsPerSecond), snap);
            if (track.kind == TrackKind::Audio) {
                const std::string path = daw::gui::common::openWavFileDialog();
                if (!path.empty()) {
                    track.clips.push_back(makeClipFromFile(path, clickedSeconds));
                    track.dirty = true;
                }
            } else {
                ArrangementMidiClip newClip;
                newClip.clip.name = "Clip " + std::to_string(track.midiClips.size() + 1);
                newClip.clip.startPositionBeats = tempoMap.secondsToBeat(clickedSeconds);
                track.midiClips.push_back(std::move(newClip));
                track.dirty = true;
            }
        }

        const auto& strategy = clipKindStrategy(track.kind);
        const bool isAudio = track.kind == TrackKind::Audio;
        const std::size_t clipCount = strategy.clipCount(track);
        for (std::size_t c = 0; c < clipCount; ++c) {
            const double startSeconds = strategy.startSeconds(track, c, tempoMap);
            const double duration = strategy.durationSeconds(track, c, tempoMap);
            const float clipX = laneOrigin.x + static_cast<float>(startSeconds) * pixelsPerSecond;
            const float clipWidth = static_cast<float>(std::max(4.0, duration * pixelsPerSecond));
            const ImVec2 clipMin(clipX, laneOrigin.y + kClipMargin);
            const ImVec2 clipMax(clipX + clipWidth, laneOrigin.y + kTrackLaneHeight - kClipMargin);
            const float edgeWidth = std::min(kEdgeHandleWidthPixels, (clipMax.x - clipMin.x) / 3.0f);

            ImGui::PushID(static_cast<int>(c));

            const ClipSelection clipSel{t, c};
            const auto beginDrag = [&](DragState::Mode mode) {
                DragState state;
                state.trackIndex = t;
                state.clipIndex = c;
                state.mode = mode;
                state.begin.startPositionSeconds = startSeconds;
                state.begin.lengthSeconds = duration;
                state.begin.sourceOffsetSeconds = strategy.sourceOffsetSecondsAtDragBegin(track, c);
                drag_ = state;
                selection.clickClip(clipSel, ImGui::GetIO().KeyCtrl);
            };
            const auto isDraggingThisClipAs = [&](DragState::Mode mode) {
                return drag_.has_value() && drag_->trackIndex == t && drag_->clipIndex == c && drag_->mode == mode;
            };
            const auto endDragIfDeactivated = [&] {
                if (ImGui::IsItemDeactivated() && drag_.has_value() && drag_->trackIndex == t && drag_->clipIndex == c) {
                    const float deltaX = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x;
                    if (std::abs(deltaX) > kDragClickThresholdPixels) {
                        track.dirty = true;
                    }
                    ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
                    drag_.reset();
                }
            };

            if (strategy.supportsTrimStart()) {
                ImGui::SetCursorScreenPos(clipMin);
                ImGui::InvisibleButton("trim_start", ImVec2(edgeWidth, clipMax.y - clipMin.y));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                if (ImGui::IsItemActivated()) {
                    beginDrag(DragState::Mode::TrimStart);
                }
                if (isDraggingThisClipAs(DragState::Mode::TrimStart) && ImGui::IsItemActive()) {
                    const double rawDeltaSeconds =
                        static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) / pixelsPerSecond;
                    strategy.trimStart(track, c, drag_->begin, rawDeltaSeconds, snap);
                }
                endDragIfDeactivated();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    clipToRemove = {t, c};
                }
            }

            const float bodyStartX = strategy.supportsTrimStart() ? clipMin.x + edgeWidth : clipMin.x;
            const float bodyWidth = std::max(0.0f, clipMax.x - bodyStartX - edgeWidth);
            ImGui::SetCursorScreenPos(ImVec2(bodyStartX, clipMin.y));
            ImGui::InvisibleButton("body", ImVec2(bodyWidth, clipMax.y - clipMin.y));
            if (ImGui::IsItemActivated()) {
                beginDrag(DragState::Mode::Move);
            }
            if (isDraggingThisClipAs(DragState::Mode::Move) && ImGui::IsItemActive()) {
                const float deltaX = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x;
                const double rawNewStart =
                    drag_->begin.startPositionSeconds + static_cast<double>(deltaX) / pixelsPerSecond;
                strategy.moveTo(track, c, rawNewStart, snap);
            }
            endDragIfDeactivated();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                clipToRemove = {t, c};
            }

            ImGui::SetCursorScreenPos(ImVec2(clipMax.x - edgeWidth, clipMin.y));
            ImGui::InvisibleButton("trim_end", ImVec2(edgeWidth, clipMax.y - clipMin.y));
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }
            if (ImGui::IsItemActivated()) {
                beginDrag(DragState::Mode::TrimEnd);
            }
            if (isDraggingThisClipAs(DragState::Mode::TrimEnd) && ImGui::IsItemActive()) {
                const double rawDeltaSeconds =
                    static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) / pixelsPerSecond;
                strategy.trimEnd(track, c, drag_->begin, rawDeltaSeconds, snap);
            }
            endDragIfDeactivated();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                clipToRemove = {t, c};
            }

            const bool isBeingDragged = drag_.has_value() && drag_->trackIndex == t && drag_->clipIndex == c;
            const bool isSelected = selection.isClipSelected(clipSel);
            const ImU32 fillColor = isAudio ? (isBeingDragged ? IM_COL32(120, 150, 210, 230) : IM_COL32(90, 110, 170, 220))
                                             : (isBeingDragged ? IM_COL32(140, 200, 130, 230) : IM_COL32(100, 170, 90, 220));
            const ImU32 borderColor = isAudio ? (isSelected ? IM_COL32(255, 220, 90, 255) : IM_COL32(160, 180, 230, 255))
                                               : (isSelected ? IM_COL32(255, 220, 90, 255) : IM_COL32(170, 220, 160, 255));
            const ImU32 textColor = isAudio ? IM_COL32(20, 20, 25, 255) : IM_COL32(15, 25, 15, 255);
            const float borderThickness = isSelected ? 2.5f : 1.0f;

            drawList->AddRectFilled(clipMin, clipMax, fillColor, 3.0f);
            if (!isAudio) {
                drawList->AddRect(clipMin, clipMax, borderColor, 3.0f, 0, borderThickness);
            }
            drawList->PushClipRect(clipMin, clipMax, true);
            if (isAudio) {
                drawMiniWaveform(drawList, track.clips[c].clip, clipMin, clipMax);
            }
            const std::string label = strategy.label(track, c);
            drawList->AddText(ImVec2(clipMin.x + 4.0f, clipMin.y + 4.0f), textColor, label.c_str());
            drawList->PopClipRect();
            if (isAudio) {
                drawList->AddRect(clipMin, clipMax, borderColor, 3.0f, 0, borderThickness);
            }

            ImGui::PopID();
        }
        ImGui::PopID();
    }

    if (selection.isMarqueeActive()) {
        const ImVec2 mousePos = ImGui::GetIO().MousePos;
        const ScreenRect rect = selection.marqueeRect(mousePos.x, mousePos.y);
        drawList->AddRectFilled(ImVec2(rect.minX, rect.minY), ImVec2(rect.maxX, rect.maxY), IM_COL32(120, 170, 255, 60));
        drawList->AddRect(ImVec2(rect.minX, rect.minY), ImVec2(rect.maxX, rect.maxY), IM_COL32(160, 200, 255, 200));
    }

    if (projectState.loopEnabled && projectState.loopEndSeconds > projectState.loopStartSeconds) {
        const float regionX0 = originScreen.x + static_cast<float>(projectState.loopStartSeconds) * pixelsPerSecond;
        const float regionX1 = originScreen.x + static_cast<float>(projectState.loopEndSeconds) * pixelsPerSecond;
        drawList->AddRectFilled(ImVec2(regionX0, rulerTopY), ImVec2(regionX1, originScreen.y + bodyHeight),
                                 IM_COL32(255, 210, 80, 25));
    }

    // ---- Keyboard shortcuts -----------------------------------------------------------------
    if (!ImGui::GetIO().WantTextInput) {
        const bool ctrl = ImGui::GetIO().KeyCtrl;
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) {
            clipboard.copySelection(tracks, selection, statusMessage);
        }
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false) && clipboard.hasContent()) {
            clipboard.paste(tracks, engine, tempoMap, selection, statusMessage);
        }
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
            clipboard.duplicateSelection(tracks, engine, tempoMap, selection, projectState, statusMessage);
        }
    }

    if (engine.isLoaded()) {
        const double playheadSeconds = static_cast<double>(engine.playheadFrames()) / engine.sampleRate();
        const float playheadX = originScreen.x + static_cast<float>(playheadSeconds) * pixelsPerSecond;
        drawList->AddLine(ImVec2(playheadX, originScreen.y), ImVec2(playheadX, originScreen.y + bodyHeight),
                           IM_COL32(220, 60, 60, 255), 2.0f);
    }

    ImGui::SetCursorScreenPos(ImVec2(originScreen.x, originScreen.y + bodyHeight));
    ImGui::EndChild();

    ImGui::EndChild();

    // ---- Deferred deletion (avoids invalidating iterators/handles mid-draw) -----------------
    if (clipToRemove.has_value()) {
        const auto [removedTrackIndex, removedClipIndex] = *clipToRemove;
        ArrangementTrack& track = tracks[removedTrackIndex];
        const auto& removedStrategy = clipKindStrategy(track.kind);
        if (track.wiredChannel.has_value()) {
            if (const auto wired = removedStrategy.wiredNode(track, removedClipIndex); wired.has_value()) {
                engine.removeClipNode(*track.wiredChannel, *wired);
                if (!engine.commitGraphChanges()) {
                    statusMessage = "Errore: " + engine.lastError();
                }
            }
        }
        removedStrategy.removeAt(track, removedClipIndex);
        selection.notifyClipRemoved(removedTrackIndex, removedClipIndex);
    }
    if (trackToRemove.has_value()) {
        ArrangementTrack& track = tracks[*trackToRemove];
        if (track.wiredChannel.has_value()) {
            engine.removeTrack(*track.wiredChannel);
            if (!engine.commitGraphChanges()) {
                statusMessage = "Errore: " + engine.lastError();
            }
        }
        tracks.erase(tracks.begin() + static_cast<std::ptrdiff_t>(*trackToRemove));
        selection.notifyTrackRemoved(*trackToRemove);
    }
}

}
