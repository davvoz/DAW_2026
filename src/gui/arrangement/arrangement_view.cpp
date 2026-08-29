#include "gui/arrangement/arrangement_view.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <span>
#include <utility>

#include <imgui.h>

#include "core/midi/groove_template.hpp"
#include "core/midi/midi_quantizer.hpp"
#include "core/project/project.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "core/warping/warp_marker_track.hpp"
#include "gui/backend/playback_engine.hpp"
#include "gui/common/synthetic_tone.hpp"
#include "gui/common/win32_file_dialog.hpp"
#include "gui/mixer/mixer_view.hpp"
#include "gui/waveform_editor/waveform_columns.hpp"
#include "infrastructure/filesystem/wav_file.hpp"

namespace daw::gui::arrangement {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::graph::NodeId;
using daw::core::midi::MidiClip;
using daw::core::project::Project;
using daw::core::project::TrackKind;
using daw::core::tempo::TempoCurveType;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TempoPoint;
using daw::core::tempo::TimeSignaturePoint;
using daw::core::warping::WarpMarker;
using daw::core::warping::WarpMarkerTrack;
using daw::core::warping::WarpMode;
using daw::gui::backend::PlaybackEngine;

namespace {

constexpr float kHeaderWidth = 180.0f;
constexpr float kRulerHeight = 24.0f;
constexpr float kLoopStripHeight = 14.0f;  // the loop-region editing bar drawn above the ruler
constexpr float kTrackLaneHeight = 64.0f;
constexpr float kClipMargin = 3.0f;
constexpr double kDefaultToneFrequencyHz = 440.0;
constexpr float kDefaultToneDurationSeconds = 2.0f;
constexpr double kMinTimelineSeconds = 30.0;
constexpr double kDefaultMidiClipBeats = 4.0;  // one 4/4 bar, for a freshly added empty clip
constexpr float kDragClickThresholdPixels = 2.0f;
constexpr float kEdgeHandleWidthPixels = 6.0f;  // width of the left/right trim grab strips on a clip

// WarpMode labels for the clip editor's mode combo, in enum declaration
// order (core/warping/warp_mode.hpp) — index into this array with the
// combo's own selected index, not the enum value itself, since WarpMode has
// no guaranteed underlying values to index by directly.
constexpr std::array<const char*, 5> kWarpModeLabels{"Beats", "Tones", "Texture", "Complex", "Complex Pro"};

int warpModeToComboIndex(WarpMode mode) {
    switch (mode) {
        case WarpMode::Beats:
            return 0;
        case WarpMode::Tones:
            return 1;
        case WarpMode::Texture:
            return 2;
        case WarpMode::Complex:
            return 3;
        case WarpMode::ComplexPro:
            return 4;
    }
    return 3;
}

WarpMode comboIndexToWarpMode(int index) {
    switch (index) {
        case 0:
            return WarpMode::Beats;
        case 1:
            return WarpMode::Tones;
        case 2:
            return WarpMode::Texture;
        case 4:
            return WarpMode::ComplexPro;
        default:
            return WarpMode::Complex;
    }
}
constexpr double kMinClipSeconds = 0.05;        // trim clamp floor, audio clips
constexpr double kMinClipBeats = 0.0625;        // trim clamp floor, MIDI clips (a 64th note)
constexpr double kMinLoopLengthSeconds = 0.1;   // resize clamp floor, loop region

double clipDurationSeconds(const AudioClip& clip) {
    if (!clip.source || clip.source->sampleRate <= 0.0) {
        return 0.0;
    }
    const double sourceDuration = static_cast<double>(clip.source->numFrames()) / clip.source->sampleRate;
    const double available = std::max(0.0, sourceDuration - clip.sourceOffsetSeconds);
    return clip.sourceLengthSeconds.has_value() ? std::min(*clip.sourceLengthSeconds, available) : available;
}

double midiClipDurationBeats(const MidiClip& clip) {
    if (clip.lengthBeats.has_value()) {
        return std::max(0.0, *clip.lengthBeats);
    }
    double maxEnd = 0.0;
    for (const auto& note : clip.notes) {
        maxEnd = std::max(maxEnd, note.startBeat + note.durationBeats);
    }
    if (clip.loopEnabled && clip.loopRegion.isValid()) {
        maxEnd = std::max(maxEnd, clip.loopRegion.length());
    }
    return maxEnd > 0.0 ? maxEnd : kDefaultMidiClipBeats;
}

// Draws a minified min/max waveform (channel 0 only, same downsampling as
// the full-size editor's own canvas — see gui/waveform_editor/waveform_view.cpp)
// directly inside a clip's rectangle on the timeline, honoring trim
// (sourceOffsetSeconds/sourceLengthSeconds) so what's drawn matches what
// actually plays, not the whole source file regardless of trim.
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
        result.label = std::filesystem::path(path).stem().string();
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
                                              /*sampleRate=*/44100.0);
    result.clip.startPositionSeconds = startPositionSeconds;
    result.label = "Tono " + std::to_string(static_cast<int>(kDefaultToneFrequencyHz)) + "Hz";
    return result;
}

}  // namespace

ArrangementView::ArrangementView() = default;

void ArrangementView::draw(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine, TempoMap& tempoMap) {
    ensureEngineLoaded(engine, tempoMap);
    drawToolbar(tracks, engine, tempoMap);
    ImGui::Separator();
    drawTimeline(tracks, engine, tempoMap);
    ImGui::Separator();
    if (selection_.has_value()) {
        drawSelectedClipEditor(tracks, tempoMap);
        ImGui::Separator();
    }
    ImGui::TextUnformatted("Mixer");
    ImGui::BeginChild("arrangement_mixer", ImVec2(0, 0));
    daw::gui::mixer::MixerView mixerView;
    mixerView.draw(engine);
    ImGui::EndChild();
    syncDirtyTracks(tracks, engine);
}

void ArrangementView::drawToolbar(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine, TempoMap& tempoMap) {
    if (ImGui::Button("+ Traccia Audio")) {
        ArrangementTrack track;
        track.name = "Audio " + std::to_string(tracks.size() + 1);
        track.kind = TrackKind::Audio;
        tracks.push_back(std::move(track));  // starts dirty (ArrangementTrack's own default) - wired on the next sync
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

    if (ImGui::Checkbox("Loop", &loopEnabled_)) {
        engine.setLoopEnabled(loopEnabled_);
    }
    ImGui::SameLine();

    ImGui::Checkbox("Snap", &snapToGridEnabled_);
    ImGui::SameLine();

    ImGui::SetNextItemWidth(120.0f);
    ImGui::SliderFloat("Zoom", &pixelsPerSecond_, 10.0f, 400.0f, "%.0f px/s");
    ImGui::SameLine();

    // The project's single shared tempo (replaces the old per-clip-tab BPM
    // field — see this increment's own notes): every audio clip's warp
    // mapping and every MIDI clip's beat placement read from this same
    // TempoMap, not an isolated local guess.
    float bpm = static_cast<float>(tempoMap.point(0).bpm);
    ImGui::SetNextItemWidth(100.0f);
    if (ImGui::SliderFloat("BPM", &bpm, 40.0f, 220.0f)) {
        // MIDI clips are placed in beats (startPositionBeats), so they
        // already track the grid automatically as tempoMap changes. Audio
        // clips are placed in absolute seconds (see AudioClip's own
        // comment on startPositionSeconds) — with nothing done here they'd
        // stay put in time while the bar/beat grid moves under them.
        // Reproject every audio clip's position (and the loop region, same
        // seconds-based placement) from its beat position under the *old*
        // tempo to seconds under the *new* one, so everything stays on the
        // same beat of the grid when the tempo changes — this is purely
        // about *where* a clip sits on the timeline; its internal playback
        // speed is untouched (still governed by warpEnabled, see
        // AudioClip's own comment).
        const double loopStartBeats = tempoMap.secondsToBeat(loopStartSeconds_);
        const double loopEndBeats = tempoMap.secondsToBeat(loopEndSeconds_);
        std::vector<std::vector<double>> clipBeats(tracks.size());
        for (std::size_t t = 0; t < tracks.size(); ++t) {
            clipBeats[t].reserve(tracks[t].clips.size());
            for (const auto& arrangementClip : tracks[t].clips) {
                clipBeats[t].push_back(tempoMap.secondsToBeat(arrangementClip.clip.startPositionSeconds));
            }
        }

        tempoMap.movePoint(0, TempoPoint{tempoMap.point(0).beatPosition, bpm, tempoMap.point(0).curveToNext});

        loopStartSeconds_ = tempoMap.beatToSeconds(loopStartBeats);
        loopEndSeconds_ = tempoMap.beatToSeconds(loopEndBeats);
        // Loop region is transport state, pushed to the engine directly
        // (no rebuild involved, see PlaybackEngine::setLoopRegion's own
        // doc comment) — without this call the engine keeps looping at the
        // *old* seconds values even though the view's own loop strip
        // already redrew at the new, grid-correct ones, until the next
        // unrelated drag on the loop strip happens to call this too.
        engine.setLoopRegion(loopStartSeconds_, loopEndSeconds_);
        for (std::size_t t = 0; t < tracks.size(); ++t) {
            for (std::size_t i = 0; i < tracks[t].clips.size(); ++i) {
                tracks[t].clips[i].clip.startPositionSeconds = tempoMap.beatToSeconds(clipBeats[t][i]);
            }
            // Every audio clip's position just moved (see above) and warped
            // clips also re-render against the new tempo (see
            // dsp::clip::prepareClipBuffer) — every track needs a resync,
            // not just ones with a clip whose value literally changed here.
            tracks[t].dirty = true;
        }
    }
    ImGui::SameLine();

    // The project's time signature — drives the ruler's bar/beat grid
    // below (see drawTimeline()). Purely a display/editing concern of this
    // view today, see timeSignatureMap_'s own comment.
    int numerator = static_cast<int>(timeSignatureMap_.point(0).numerator);
    int denominator = static_cast<int>(timeSignatureMap_.point(0).denominator);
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
        timeSignatureMap_.movePoint(0, TimeSignaturePoint{0, static_cast<std::uint32_t>(numerator),
                                                            static_cast<std::uint32_t>(denominator)});
    }
    ImGui::SameLine();

    if (engine.isLoaded()) {
        ImGui::Text("%.2fs", static_cast<double>(engine.playheadFrames()) / engine.sampleRate());
    }

    ImGui::TextWrapped("%s", statusMessage_.c_str());
    ImGui::TextDisabled("Seleziona una clip e usa Ctrl+C / Ctrl+V per copiarla e incollarla alla posizione della playhead.");
    ImGui::TextDisabled(
        "Trascina sulla barra sopra il righello per definire la regione di loop; trascina i bordi per "
        "ridimensionarla, il centro per spostarla, click destro per cancellarla.");
}

void ArrangementView::drawTimeline(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine,
                                    const TempoMap& tempoMap) {
    const float bodyHeight =
        kTrackLaneHeight * static_cast<float>(std::max<std::size_t>(tracks.size(), 1)) + kRulerHeight + kLoopStripHeight;
    ImGui::BeginChild("arrangement_body", ImVec2(0, std::min(bodyHeight + 16.0f, 380.0f)), true);

    ImGui::BeginChild("arrangement_headers", ImVec2(kHeaderWidth, bodyHeight), false);
    ImGui::Dummy(ImVec2(0, kRulerHeight + kLoopStripHeight));  // aligns headers with the ruler row on the right

    std::optional<std::size_t> trackToRemove;
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        ArrangementTrack& track = tracks[t];
        ImGui::PushID(static_cast<int>(t));
        ImGui::BeginChild("header", ImVec2(0, kTrackLaneHeight), false);

        char nameBuffer[128];
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", track.name.c_str());
        ImGui::SetNextItemWidth(kHeaderWidth - 16.0f);
        if (ImGui::InputText("##name", nameBuffer, sizeof(nameBuffer))) {
            track.name = nameBuffer;
            // Not marked dirty: Mixer has no renameChannel() (its own
            // channel name is set once, at addTrack() time), so a resync
            // here would churn every clip node in the track for no audible
            // effect — the Mixer view's channel label is a known, accepted
            // stale-until-next-full-load gap, not something this pass fixes.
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
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) {
            trackToRemove = t;
        }

        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::EndChild();  // arrangement_headers

    ImGui::SameLine();

    ImGui::BeginChild("arrangement_timeline", ImVec2(0, bodyHeight), false, ImGuiWindowFlags_HorizontalScrollbar);

    double contentDurationSeconds = kMinTimelineSeconds;
    for (const auto& track : tracks) {
        for (const auto& clip : track.clips) {
            contentDurationSeconds =
                std::max(contentDurationSeconds, clip.clip.startPositionSeconds + clipDurationSeconds(clip.clip) + 5.0);
        }
        for (const auto& midiClip : track.midiClips) {
            const double endSeconds =
                tempoMap.beatToSeconds(midiClip.clip.startPositionBeats + midiClipDurationBeats(midiClip.clip));
            contentDurationSeconds = std::max(contentDurationSeconds, endSeconds + 5.0);
        }
    }
    const float contentWidth = static_cast<float>(contentDurationSeconds) * pixelsPerSecond_;

    const ImVec2 originScreen = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float rulerTopY = originScreen.y + kLoopStripHeight;

    // Snaps to the nearest grid line, where the grid resolution is the
    // denominator-note of whichever time signature governs the position
    // being snapped (4/4 -> quarter note, 6/8 -> eighth note, etc.) rather
    // than a fixed quarter note, so the grid actually follows the bar/beat
    // signature the ruler is drawn against (see the bar/beat grid loop
    // below). When snapToGridEnabled_ is on; a no-op otherwise. Used by
    // every interactive placement below: clip move/trim, loop region
    // create/move/resize, double-click clip creation.
    const auto gridResolutionBeatsAt = [&](double beats) {
        return 4.0 / static_cast<double>(timeSignatureMap_.signatureAtBeat(beats).denominator);
    };
    const auto snapSeconds = [&](double seconds) {
        if (!snapToGridEnabled_) {
            return seconds;
        }
        const double beats = tempoMap.secondsToBeat(seconds);
        return tempoMap.beatToSeconds(WarpMarkerTrack::snapToGrid(beats, gridResolutionBeatsAt(beats)));
    };
    const auto snapBeats = [&](double beats) {
        return snapToGridEnabled_ ? WarpMarkerTrack::snapToGrid(beats, gridResolutionBeatsAt(beats)) : beats;
    };

    // --- Loop strip: click-drag to define/move/resize the loop region,
    // right-click to clear it. Mirrors the clip trim/move interactions
    // below (edge handles vs. body vs. empty-space), just for the one loop
    // region instead of a clip list. Applied live to the engine (see
    // PlaybackEngine::setLoopRegion) — no rebuild needed, this is transport
    // state, not arrangement content.
    {
        const bool loopRegionValid = loopEndSeconds_ > loopStartSeconds_;
        ImGui::SetCursorScreenPos(originScreen);
        ImGui::InvisibleButton("loop_strip", ImVec2(contentWidth, kLoopStripHeight));
        const float loopStripMouseX = ImGui::GetIO().MousePos.x - originScreen.x;

        if (ImGui::IsItemActivated()) {
            const float loopStartX = static_cast<float>(loopStartSeconds_) * pixelsPerSecond_;
            const float loopEndX = static_cast<float>(loopEndSeconds_) * pixelsPerSecond_;
            LoopDragState state;
            state.startSecondsAtDragBegin = loopStartSeconds_;
            state.endSecondsAtDragBegin = loopEndSeconds_;
            if (loopRegionValid && std::abs(loopStripMouseX - loopStartX) <= kEdgeHandleWidthPixels) {
                state.mode = LoopDragState::Mode::ResizeStart;
            } else if (loopRegionValid && std::abs(loopStripMouseX - loopEndX) <= kEdgeHandleWidthPixels) {
                state.mode = LoopDragState::Mode::ResizeEnd;
            } else if (loopRegionValid && loopStripMouseX > loopStartX && loopStripMouseX < loopEndX) {
                state.mode = LoopDragState::Mode::Move;
            } else {
                state.mode = LoopDragState::Mode::Create;
                state.anchorSeconds = snapSeconds(std::max(0.0, static_cast<double>(loopStripMouseX) / pixelsPerSecond_));
            }
            loopDrag_ = state;
        }
        if (loopDrag_.has_value() && ImGui::IsItemActive()) {
            const double deltaSeconds =
                static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) / pixelsPerSecond_;
            switch (loopDrag_->mode) {
                case LoopDragState::Mode::Create: {
                    const double seconds = snapSeconds(std::max(0.0, static_cast<double>(loopStripMouseX) / pixelsPerSecond_));
                    loopStartSeconds_ = std::min(loopDrag_->anchorSeconds, seconds);
                    loopEndSeconds_ = std::max(loopDrag_->anchorSeconds, seconds);
                    break;
                }
                case LoopDragState::Mode::Move: {
                    const double length = loopDrag_->endSecondsAtDragBegin - loopDrag_->startSecondsAtDragBegin;
                    loopStartSeconds_ = std::max(0.0, snapSeconds(loopDrag_->startSecondsAtDragBegin + deltaSeconds));
                    loopEndSeconds_ = loopStartSeconds_ + length;
                    break;
                }
                case LoopDragState::Mode::ResizeStart: {
                    const double maxStart = loopDrag_->endSecondsAtDragBegin - kMinLoopLengthSeconds;
                    loopStartSeconds_ =
                        std::clamp(snapSeconds(loopDrag_->startSecondsAtDragBegin + deltaSeconds), 0.0, maxStart);
                    break;
                }
                case LoopDragState::Mode::ResizeEnd: {
                    const double minEnd = loopDrag_->startSecondsAtDragBegin + kMinLoopLengthSeconds;
                    loopEndSeconds_ = std::max(snapSeconds(loopDrag_->endSecondsAtDragBegin + deltaSeconds), minEnd);
                    break;
                }
            }
            engine.setLoopRegion(loopStartSeconds_, loopEndSeconds_);
        }
        if (ImGui::IsItemDeactivated()) {
            ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
            loopDrag_.reset();
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            loopStartSeconds_ = 0.0;
            loopEndSeconds_ = 0.0;
            engine.setLoopRegion(loopStartSeconds_, loopEndSeconds_);
        }

        drawList->AddRectFilled(originScreen, ImVec2(originScreen.x + contentWidth, originScreen.y + kLoopStripHeight),
                                 IM_COL32(45, 45, 50, 255));
        if (loopRegionValid) {
            const float regionX0 = originScreen.x + static_cast<float>(loopStartSeconds_) * pixelsPerSecond_;
            const float regionX1 = originScreen.x + static_cast<float>(loopEndSeconds_) * pixelsPerSecond_;
            drawList->AddRectFilled(ImVec2(regionX0, originScreen.y), ImVec2(regionX1, originScreen.y + kLoopStripHeight),
                                     loopEnabled_ ? IM_COL32(255, 210, 80, 235) : IM_COL32(140, 140, 150, 200));
        }
    }

    // --- Ruler: click/drag to seek ---
    ImGui::SetCursorScreenPos(ImVec2(originScreen.x, rulerTopY));
    ImGui::InvisibleButton("ruler", ImVec2(contentWidth, kRulerHeight));
    if (ImGui::IsItemActive() && engine.isLoaded()) {
        const float localX = ImGui::GetIO().MousePos.x - originScreen.x;
        engine.seek(std::max(0.0, static_cast<double>(localX) / pixelsPerSecond_));
    }
    drawList->AddRectFilled(ImVec2(originScreen.x, rulerTopY), ImVec2(originScreen.x + contentWidth, rulerTopY + kRulerHeight),
                             IM_COL32(50, 50, 55, 255));

    // Bar/beat grid, not raw seconds (the user's own request — a musician
    // reads a timeline in bars, not stopwatch time): each bar gets a tall
    // tick and a 1-based number label (MusicalPosition's own display
    // convention); when zoomed in enough that individual beats are
    // actually distinguishable on screen, each beat inside the bar also
    // gets a thin unlabeled tick. Both `tempoMap` (beat<->seconds) and
    // `timeSignatureMap_` (beat<->bar/beat) drive this, so a tempo or
    // signature change immediately reshapes the grid.
    constexpr std::int64_t kMaxRulerBars = 4000;  // safety cap against a pathological zoom/tempo, not a real limit
    for (std::int64_t bar = 0; bar < kMaxRulerBars; ++bar) {
        const double barStartBeat = timeSignatureMap_.musicalPositionToBeat({bar, 0, 0});
        const double barStartSeconds = tempoMap.beatToSeconds(barStartBeat);
        if (barStartSeconds > contentDurationSeconds) {
            break;
        }
        const float barX = originScreen.x + static_cast<float>(barStartSeconds) * pixelsPerSecond_;
        drawList->AddLine(ImVec2(barX, rulerTopY + 4.0f), ImVec2(barX, rulerTopY + kRulerHeight),
                           IM_COL32(190, 190, 200, 255));
        char label[16];
        std::snprintf(label, sizeof(label), "%lld", static_cast<long long>(bar + 1));
        drawList->AddText(ImVec2(barX + 2.0f, rulerTopY + 2.0f), IM_COL32(210, 210, 215, 255), label);

        const double nextBarStartBeat = timeSignatureMap_.musicalPositionToBeat({bar + 1, 0, 0});
        const double beatsInThisBar = nextBarStartBeat - barStartBeat;
        const double nextBarStartSeconds = tempoMap.beatToSeconds(nextBarStartBeat);
        const double pixelsPerBeat =
            beatsInThisBar > 0.0 ? (nextBarStartSeconds - barStartSeconds) * pixelsPerSecond_ / beatsInThisBar : 0.0;
        if (pixelsPerBeat > 14.0) {
            for (double beat = 1.0; beat < beatsInThisBar - 1e-9; beat += 1.0) {
                const double beatSeconds = tempoMap.beatToSeconds(barStartBeat + beat);
                const float beatX = originScreen.x + static_cast<float>(beatSeconds) * pixelsPerSecond_;
                drawList->AddLine(ImVec2(beatX, rulerTopY + 14.0f), ImVec2(beatX, rulerTopY + kRulerHeight),
                                   IM_COL32(130, 130, 140, 255));
            }
        }
    }

    // --- Track lanes ---
    std::optional<std::pair<std::size_t, std::size_t>> audioClipToRemove;
    std::optional<std::pair<std::size_t, std::size_t>> midiClipToRemove;
    for (std::size_t t = 0; t < tracks.size(); ++t) {
        ArrangementTrack& track = tracks[t];
        const ImVec2 laneOrigin(originScreen.x, rulerTopY + kRulerHeight + static_cast<float>(t) * kTrackLaneHeight);
        ImGui::SetCursorScreenPos(laneOrigin);
        ImGui::PushID(static_cast<int>(1000 + t));
        // Without this, the lane background — submitted first and covering
        // the whole row — permanently claims ImGui's hover for the frame at
        // any pixel inside it (ItemHoverable's "first hoverable widget at
        // this position wins" rule), so every clip's own InvisibleButton
        // drawn on top of it would never register as hovered/clicked at
        // all: clicking a clip was silently clicking the lane underneath
        // it instead. SetNextItemAllowOverlap() lets a later-submitted
        // overlapping widget (each clip below) still win hover normally.
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("lane", ImVec2(contentWidth, kTrackLaneHeight));
        const bool laneDoubleClicked = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        const bool laneClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        drawList->AddRectFilled(laneOrigin, ImVec2(laneOrigin.x + contentWidth, laneOrigin.y + kTrackLaneHeight),
                                 (t % 2 == 0) ? IM_COL32(38, 38, 42, 255) : IM_COL32(33, 33, 37, 255));

        if (laneClicked) {
            selection_.reset();
        }

        if (laneDoubleClicked) {
            const float localX = ImGui::GetIO().MousePos.x - laneOrigin.x;
            const double clickedSeconds = snapSeconds(std::max(0.0, static_cast<double>(localX) / pixelsPerSecond_));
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

        if (track.kind == TrackKind::Audio) {
            for (std::size_t c = 0; c < track.clips.size(); ++c) {
                ArrangementClip& arrangementClip = track.clips[c];
                AudioClip& clip = arrangementClip.clip;
                const double duration = clipDurationSeconds(clip);
                const float clipX = laneOrigin.x + static_cast<float>(clip.startPositionSeconds) * pixelsPerSecond_;
                const float clipWidth = static_cast<float>(std::max(4.0, duration * pixelsPerSecond_));
                const ImVec2 clipMin(clipX, laneOrigin.y + kClipMargin);
                const ImVec2 clipMax(clipX + clipWidth, laneOrigin.y + kTrackLaneHeight - kClipMargin);
                const float edgeWidth = std::min(kEdgeHandleWidthPixels, (clipMax.x - clipMin.x) / 3.0f);
                const double sourceDurationTotal =
                    clip.source && clip.source->sampleRate > 0.0
                        ? static_cast<double>(clip.source->numFrames()) / clip.source->sampleRate
                        : 0.0;

                ImGui::PushID(static_cast<int>(c));

                const auto beginDrag = [&](DragState::Mode mode) {
                    // Select immediately on mouse-down, not only on a
                    // release-without-drag: this is what actually opens the
                    // inline editor below, and waiting for a "was this a
                    // click or a drag" judgement at release time made
                    // selecting feel unreliable.
                    DragState state;
                    state.trackIndex = t;
                    state.clipIndex = c;
                    state.mode = mode;
                    state.startPositionAtDragBeginSeconds = clip.startPositionSeconds;
                    state.sourceOffsetAtDragBeginSeconds = clip.sourceOffsetSeconds;
                    state.lengthAtDragBeginSeconds = duration;
                    drag_ = state;
                    selection_ = Selection{t, c};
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

                // --- Left edge: trim start (non-destructive) ---
                ImGui::SetCursorScreenPos(clipMin);
                ImGui::InvisibleButton("trim_start", ImVec2(edgeWidth, clipMax.y - clipMin.y));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                if (ImGui::IsItemActivated()) {
                    beginDrag(DragState::Mode::TrimStart);
                }
                if (isDraggingThisClipAs(DragState::Mode::TrimStart) && ImGui::IsItemActive()) {
                    // Shifting sourceOffsetSeconds and startPositionSeconds
                    // by the same delta keeps the clip's *end* fixed on the
                    // timeline while its start trims — offset + length is
                    // an invariant under this delta (see the clamps below),
                    // so no separate clamp is needed to keep the end inside
                    // the source's own bounds.
                    double deltaSeconds = static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) /
                                           pixelsPerSecond_;
                    deltaSeconds = snapSeconds(drag_->startPositionAtDragBeginSeconds + deltaSeconds) -
                                    drag_->startPositionAtDragBeginSeconds;
                    deltaSeconds = std::max(deltaSeconds, -drag_->sourceOffsetAtDragBeginSeconds);
                    deltaSeconds = std::max(deltaSeconds, -drag_->startPositionAtDragBeginSeconds);
                    deltaSeconds = std::min(deltaSeconds, drag_->lengthAtDragBeginSeconds - kMinClipSeconds);
                    clip.sourceOffsetSeconds = drag_->sourceOffsetAtDragBeginSeconds + deltaSeconds;
                    clip.startPositionSeconds = drag_->startPositionAtDragBeginSeconds + deltaSeconds;
                    clip.sourceLengthSeconds = drag_->lengthAtDragBeginSeconds - deltaSeconds;
                }
                endDragIfDeactivated();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    audioClipToRemove = {t, c};
                }

                // --- Body: move (existing behavior) ---
                const float bodyWidth = std::max(0.0f, clipMax.x - clipMin.x - 2.0f * edgeWidth);
                ImGui::SetCursorScreenPos(ImVec2(clipMin.x + edgeWidth, clipMin.y));
                ImGui::InvisibleButton("body", ImVec2(bodyWidth, clipMax.y - clipMin.y));
                if (ImGui::IsItemActivated()) {
                    beginDrag(DragState::Mode::Move);
                }
                if (isDraggingThisClipAs(DragState::Mode::Move) && ImGui::IsItemActive()) {
                    const float deltaX = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x;
                    const double rawStart =
                        drag_->startPositionAtDragBeginSeconds + static_cast<double>(deltaX) / pixelsPerSecond_;
                    clip.startPositionSeconds = std::max(0.0, snapSeconds(rawStart));
                }
                endDragIfDeactivated();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    audioClipToRemove = {t, c};
                }

                // --- Right edge: trim end ---
                ImGui::SetCursorScreenPos(ImVec2(clipMax.x - edgeWidth, clipMin.y));
                ImGui::InvisibleButton("trim_end", ImVec2(edgeWidth, clipMax.y - clipMin.y));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                if (ImGui::IsItemActivated()) {
                    beginDrag(DragState::Mode::TrimEnd);
                }
                if (isDraggingThisClipAs(DragState::Mode::TrimEnd) && ImGui::IsItemActive()) {
                    const double deltaSeconds =
                        static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) / pixelsPerSecond_;
                    const double available =
                        std::max(kMinClipSeconds, sourceDurationTotal - drag_->sourceOffsetAtDragBeginSeconds);
                    const double rawLength = drag_->lengthAtDragBeginSeconds + deltaSeconds;
                    const double snappedLength = snapSeconds(clip.startPositionSeconds + rawLength) - clip.startPositionSeconds;
                    clip.sourceLengthSeconds = std::clamp(snappedLength, kMinClipSeconds, available);
                }
                endDragIfDeactivated();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    audioClipToRemove = {t, c};
                }

                const bool isBeingDragged = drag_.has_value() && drag_->trackIndex == t && drag_->clipIndex == c;
                const bool isSelected = selection_.has_value() && selection_->trackIndex == t && selection_->clipIndex == c;
                drawList->AddRectFilled(clipMin, clipMax,
                                         isBeingDragged ? IM_COL32(120, 150, 210, 230) : IM_COL32(90, 110, 170, 220), 3.0f);
                drawList->PushClipRect(clipMin, clipMax, true);
                drawMiniWaveform(drawList, clip, clipMin, clipMax);
                drawList->AddText(ImVec2(clipMin.x + 4.0f, clipMin.y + 4.0f), IM_COL32(20, 20, 25, 255),
                                   arrangementClip.label.c_str());
                drawList->PopClipRect();
                drawList->AddRect(clipMin, clipMax, isSelected ? IM_COL32(255, 220, 90, 255) : IM_COL32(160, 180, 230, 255),
                                   3.0f, 0, isSelected ? 2.5f : 1.0f);

                ImGui::PopID();
            }
        } else {
            for (std::size_t c = 0; c < track.midiClips.size(); ++c) {
                ArrangementMidiClip& arrangementClip = track.midiClips[c];
                MidiClip& clip = arrangementClip.clip;
                const double startSeconds = tempoMap.beatToSeconds(clip.startPositionBeats);
                const double lengthBeats = midiClipDurationBeats(clip);
                const double endSeconds = tempoMap.beatToSeconds(clip.startPositionBeats + lengthBeats);
                const float clipX = laneOrigin.x + static_cast<float>(startSeconds) * pixelsPerSecond_;
                const float clipWidth = static_cast<float>(std::max(4.0, (endSeconds - startSeconds) * pixelsPerSecond_));
                const ImVec2 clipMin(clipX, laneOrigin.y + kClipMargin);
                const ImVec2 clipMax(clipX + clipWidth, laneOrigin.y + kTrackLaneHeight - kClipMargin);
                // Only a right-edge (end/length) trim handle — no left-edge
                // handle: unlike an audio clip, a MIDI clip has no separate
                // "source" to non-destructively reveal/hide from the start
                // (note.startBeat is already clip-local), so a start-trim
                // would just be a second, differently-labeled way to do
                // exactly what dragging the body already does — not a real
                // extra capability, and confusing to offer as if it were
                // one (see ARCHITECTURE.md, this increment's own entry).
                const float edgeWidth = std::min(kEdgeHandleWidthPixels, (clipMax.x - clipMin.x) / 3.0f);

                ImGui::PushID(static_cast<int>(c));

                const auto beginDrag = [&](DragState::Mode mode) {
                    // See the audio-clip loop above for why selection
                    // happens on mouse-down, not on a release-without-drag.
                    DragState state;
                    state.trackIndex = t;
                    state.clipIndex = c;
                    state.mode = mode;
                    state.startPositionAtDragBeginSeconds = startSeconds;
                    state.lengthAtDragBeginBeats = lengthBeats;
                    drag_ = state;
                    selection_ = Selection{t, c};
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

                // --- Body: move ---
                const float bodyWidth = std::max(0.0f, clipMax.x - clipMin.x - edgeWidth);
                ImGui::SetCursorScreenPos(clipMin);
                ImGui::InvisibleButton("body", ImVec2(bodyWidth, clipMax.y - clipMin.y));
                if (ImGui::IsItemActivated()) {
                    beginDrag(DragState::Mode::Move);
                }
                if (isDraggingThisClipAs(DragState::Mode::Move) && ImGui::IsItemActive()) {
                    const float deltaX = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x;
                    const double newSeconds = std::max(
                        0.0, drag_->startPositionAtDragBeginSeconds + static_cast<double>(deltaX) / pixelsPerSecond_);
                    clip.startPositionBeats = snapBeats(tempoMap.secondsToBeat(newSeconds));
                }
                endDragIfDeactivated();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    midiClipToRemove = {t, c};
                }

                // --- Right edge: trim end ---
                ImGui::SetCursorScreenPos(ImVec2(clipMax.x - edgeWidth, clipMin.y));
                ImGui::InvisibleButton("trim_end", ImVec2(edgeWidth, clipMax.y - clipMin.y));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                if (ImGui::IsItemActivated()) {
                    beginDrag(DragState::Mode::TrimEnd);
                }
                if (isDraggingThisClipAs(DragState::Mode::TrimEnd) && ImGui::IsItemActive()) {
                    const double deltaSeconds =
                        static_cast<double>(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x) / pixelsPerSecond_;
                    // Converted through tempoMap both ways (not a fixed
                    // px-per-beat) so this stays correct under a tempo ramp,
                    // same reasoning as the ruler's own bar grid.
                    const double endSecondsAtDragBegin =
                        tempoMap.beatToSeconds(clip.startPositionBeats + drag_->lengthAtDragBeginBeats);
                    const double newEndSeconds = endSecondsAtDragBegin + deltaSeconds;
                    const double newLengthBeats =
                        snapBeats(tempoMap.secondsToBeat(newEndSeconds)) - clip.startPositionBeats;
                    clip.lengthBeats = std::max(kMinClipBeats, newLengthBeats);
                }
                endDragIfDeactivated();
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    midiClipToRemove = {t, c};
                }

                const bool isBeingDragged = drag_.has_value() && drag_->trackIndex == t && drag_->clipIndex == c;
                const bool isSelected = selection_.has_value() && selection_->trackIndex == t && selection_->clipIndex == c;
                drawList->AddRectFilled(clipMin, clipMax,
                                         isBeingDragged ? IM_COL32(140, 200, 130, 230) : IM_COL32(100, 170, 90, 220), 3.0f);
                drawList->AddRect(clipMin, clipMax, isSelected ? IM_COL32(255, 220, 90, 255) : IM_COL32(170, 220, 160, 255),
                                   3.0f, 0, isSelected ? 2.5f : 1.0f);
                drawList->PushClipRect(clipMin, clipMax, true);
                drawList->AddText(ImVec2(clipMin.x + 4.0f, clipMin.y + 4.0f), IM_COL32(15, 25, 15, 255), clip.name.c_str());
                drawList->PopClipRect();

                ImGui::PopID();
            }
        }
        ImGui::PopID();
    }

    // Full-height overlay across the ruler+lanes for the active loop
    // region, drawn after the lanes (whose own backgrounds are opaque) so
    // it stays visible instead of being painted over. Only shown while
    // looping is actually enabled — the loop strip above already shows the
    // region itself regardless of enabled state.
    if (loopEnabled_ && loopEndSeconds_ > loopStartSeconds_) {
        const float regionX0 = originScreen.x + static_cast<float>(loopStartSeconds_) * pixelsPerSecond_;
        const float regionX1 = originScreen.x + static_cast<float>(loopEndSeconds_) * pixelsPerSecond_;
        drawList->AddRectFilled(ImVec2(regionX0, rulerTopY), ImVec2(regionX1, originScreen.y + bodyHeight),
                                 IM_COL32(255, 210, 80, 25));
    }

    // --- Copy/paste (Ctrl+C / Ctrl+V) ---
    // Guarded on WantTextInput rather than WantCaptureKeyboard: the latter
    // is also true just from a widget merely being interactable, which
    // would block this everywhere; WantTextInput is only true while an
    // actual text field (e.g. the track-name InputText above) has focus and
    // is handling its own Ctrl+C/Ctrl+V, so this still fires from anywhere
    // else in the view.
    if (!ImGui::GetIO().WantTextInput) {
        const bool ctrl = ImGui::GetIO().KeyCtrl;
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C, false) && selection_.has_value() &&
            selection_->trackIndex < tracks.size()) {
            const ArrangementTrack& sourceTrack = tracks[selection_->trackIndex];
            const bool isMidi = sourceTrack.kind == TrackKind::Midi;
            const std::size_t clipCount = isMidi ? sourceTrack.midiClips.size() : sourceTrack.clips.size();
            if (selection_->clipIndex < clipCount) {
                ClipboardEntry entry;
                entry.isMidi = isMidi;
                entry.sourceTrackIndex = selection_->trackIndex;
                if (isMidi) {
                    entry.midiClip = sourceTrack.midiClips[selection_->clipIndex];
                } else {
                    entry.audioClip = sourceTrack.clips[selection_->clipIndex];
                }
                clipboard_ = std::move(entry);
                statusMessage_ = "Clip copiata (Ctrl+V per incollarla alla posizione della playhead).";
            }
        }
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false) && clipboard_.has_value()) {
            pasteClipboard(tracks, engine, tempoMap);
        }
    }

    // --- Playhead ---
    if (engine.isLoaded()) {
        const double playheadSeconds = static_cast<double>(engine.playheadFrames()) / engine.sampleRate();
        const float playheadX = originScreen.x + static_cast<float>(playheadSeconds) * pixelsPerSecond_;
        drawList->AddLine(ImVec2(playheadX, originScreen.y), ImVec2(playheadX, originScreen.y + bodyHeight),
                           IM_COL32(220, 60, 60, 255), 2.0f);
    }

    ImGui::SetCursorScreenPos(ImVec2(originScreen.x, originScreen.y + bodyHeight));
    ImGui::EndChild();  // arrangement_timeline

    ImGui::EndChild();  // arrangement_body

    // Removal disconnects from the running engine and commits immediately,
    // right here — unlike every other edit in this view, it does not go
    // through syncDirtyTracks()'s throttle (see that method's own comment):
    // the clip/track object (and the wiredNode/wiredChannel identifying
    // what to disconnect) is about to be erased, so there is no "next sync
    // pass" that could still reach it, and waiting out the throttle would
    // mean a deleted clip stays audible for up to kSyncThrottleSeconds
    // after the user asked to remove it.
    if (audioClipToRemove.has_value()) {
        ArrangementTrack& track = tracks[audioClipToRemove->first];
        ArrangementClip& removedClip = track.clips[audioClipToRemove->second];
        if (track.wiredChannel.has_value() && removedClip.wiredNode.has_value()) {
            engine.removeClipNode(*track.wiredChannel, *removedClip.wiredNode);
            if (!engine.commitGraphChanges()) {
                statusMessage_ = "Errore: " + engine.lastError();
            }
        }
        track.clips.erase(track.clips.begin() + static_cast<std::ptrdiff_t>(audioClipToRemove->second));
        if (selection_.has_value() && selection_->trackIndex == audioClipToRemove->first) {
            selection_.reset();
        }
    }
    if (midiClipToRemove.has_value()) {
        ArrangementTrack& track = tracks[midiClipToRemove->first];
        ArrangementMidiClip& removedClip = track.midiClips[midiClipToRemove->second];
        if (track.wiredChannel.has_value() && removedClip.wiredNode.has_value()) {
            engine.removeClipNode(*track.wiredChannel, *removedClip.wiredNode);
            if (!engine.commitGraphChanges()) {
                statusMessage_ = "Errore: " + engine.lastError();
            }
        }
        track.midiClips.erase(track.midiClips.begin() + static_cast<std::ptrdiff_t>(midiClipToRemove->second));
        if (selection_.has_value() && selection_->trackIndex == midiClipToRemove->first) {
            selection_.reset();
        }
    }
    if (trackToRemove.has_value()) {
        ArrangementTrack& track = tracks[*trackToRemove];
        if (track.wiredChannel.has_value()) {
            engine.removeTrack(*track.wiredChannel);
            if (!engine.commitGraphChanges()) {
                statusMessage_ = "Errore: " + engine.lastError();
            }
        }
        tracks.erase(tracks.begin() + static_cast<std::ptrdiff_t>(*trackToRemove));
        if (selection_.has_value() && selection_->trackIndex == *trackToRemove) {
            selection_.reset();
        }
    }
}

void ArrangementView::drawSelectedClipEditor(std::vector<ArrangementTrack>& tracks, const TempoMap& tempoMap) {
    if (selection_->trackIndex >= tracks.size()) {
        selection_.reset();
        return;
    }
    ArrangementTrack& track = tracks[selection_->trackIndex];
    const bool isMidi = track.kind == TrackKind::Midi;
    const std::size_t clipCount = isMidi ? track.midiClips.size() : track.clips.size();
    if (selection_->clipIndex >= clipCount) {
        selection_.reset();
        return;
    }

    const bool selectionChanged = lastSyncedSelection_ != selection_;
    lastSyncedSelection_ = selection_;

    ImGui::BeginChild("clip_editor", ImVec2(0, 320.0f), true);
    const bool closeRequested = ImGui::SmallButton("Chiudi");
    ImGui::SameLine();

    if (isMidi) {
        // Conservative: unlike the audio-clip branch below, none of
        // PianoRollView/NoteInspectorView report whether they actually
        // changed anything this frame, so every open frame is assumed
        // dirty here rather than trying to detect real edits.
        track.dirty = true;
        MidiClip& clip = track.midiClips[selection_->clipIndex].clip;
        if (selectionChanged) {
            pianoRollView_ = daw::gui::pianoroll::PianoRollView(pianoRollView_.settings());
        }
        ImGui::Text("Clip MIDI \"%s\" (traccia \"%s\")", clip.name.c_str(), track.name.c_str());

        if (ImGui::Button("Quantizza")) {
            daw::core::midi::quantizeNotes(
                clip.notes, daw::core::midi::QuantizeSettings{
                                 .gridResolutionBeats = pianoRollView_.settings().gridResolutionBeats, .strengthPercent = 100.0f});
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("Swing %", &swingPercent_, 50.0f, 75.0f);
        ImGui::SameLine();
        if (ImGui::Button("Applica Swing")) {
            daw::core::midi::applyGroove(
                clip.notes, daw::core::midi::GrooveTemplate::makeSwing(pianoRollView_.settings().gridResolutionBeats, swingPercent_));
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancella note")) {
            clip.notes.clear();
        }
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &clip.loopEnabled);

        constexpr float kRightPanelWidth = 220.0f;
        ImGui::BeginChild("piano_roll_panel", ImVec2(-kRightPanelWidth, 0));
        pianoRollView_.draw(clip);
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("note_inspector_panel", ImVec2(0, 0));
        ImGui::TextUnformatted("Inspector");
        ImGui::Separator();
        noteInspector_.draw(clip.notes, pianoRollView_.selectedNoteIndex());
        ImGui::EndChild();
    } else {
        AudioClip& clip = track.clips[selection_->clipIndex].clip;
        std::string& label = track.clips[selection_->clipIndex].label;
        if (selectionChanged) {
            selectedClipWarpMarkers_.clear();
            for (std::size_t i = 0; i < clip.warpMarkers.numMarkers(); ++i) {
                const auto& marker = clip.warpMarkers.marker(i);
                selectedClipWarpMarkers_.push_back({marker.audioTimeSeconds, marker.beatPosition});
            }
        }

        ImGui::Text("Clip audio \"%s\" (traccia \"%s\")", label.c_str(), track.name.c_str());

        ImGui::BeginChild("clip_detail_panel", ImVec2(0, 250.0f));

        // Precise, not conservative: unlike the MIDI branch above, every
        // control here reports whether it actually changed something this
        // frame (ImGui widgets already return that), so `track.dirty` is
        // only set on a real edit. This matters a lot more here than it
        // used to: with warpEnabled on, syncDirtyTracks()'s ~150ms throttle
        // calls prepareClipBuffer() synchronously on the GUI thread, and
        // that path now runs the full time-stretch engine instead of a
        // zero-copy identity — marking dirty on every frame the panel is
        // merely *open* (the old policy) meant a real warped clip re-ran
        // that expensive render every ~150ms forever while the editor
        // stayed open, which is indistinguishable from a hang.
        bool audioClipChanged = false;

        if (ImGui::Button("Load WAV...")) {
            const std::string path = daw::gui::common::openWavFileDialog();
            if (!path.empty()) {
                auto buffer = std::make_shared<AudioSampleBuffer>();
                std::string loadError;
                if (daw::infrastructure::filesystem::loadWavFile(path, *buffer, loadError)) {
                    clip.source = buffer;
                    label = std::filesystem::path(path).stem().string();
                    audioClipChanged = true;
                }
            }
        }

        audioClipChanged |= ImGui::Checkbox("Warp enabled", &clip.warpEnabled);
        ImGui::SameLine();
        audioClipChanged |= ImGui::Checkbox("Loop", &clip.loopEnabled);

        // Transpose and warp mode are both parameters of the same
        // time-stretch engine that renders warpMarkers (see
        // dsp/clip/clip_renderer.cpp's renderWarped()); disabled while
        // warpEnabled is false, matching Ableton's own Clip View, where
        // these controls live inside the Warp panel and have no effect on
        // an unwarped clip.
        ImGui::BeginDisabled(!clip.warpEnabled);
        int warpModeIndex = warpModeToComboIndex(clip.warpMarkers.stretchMode);
        if (ImGui::Combo("Warp mode", &warpModeIndex, kWarpModeLabels.data(),
                          static_cast<int>(kWarpModeLabels.size()))) {
            clip.warpMarkers.stretchMode = comboIndexToWarpMode(warpModeIndex);
            audioClipChanged = true;
        }
        float pitchSemitones = static_cast<float>(clip.pitchSemitones);
        if (ImGui::SliderFloat("Transpose (semitoni)", &pitchSemitones, -24.0f, 24.0f)) {
            clip.pitchSemitones = pitchSemitones;
            audioClipChanged = true;
        }
        ImGui::EndDisabled();

        float fadeIn = static_cast<float>(clip.fadeInSeconds);
        if (ImGui::SliderFloat("Fade in (s)", &fadeIn, 0.0f, 5.0f)) {
            clip.fadeInSeconds = fadeIn;
            audioClipChanged = true;
        }
        float fadeOut = static_cast<float>(clip.fadeOutSeconds);
        if (ImGui::SliderFloat("Fade out (s)", &fadeOut, 0.0f, 5.0f)) {
            clip.fadeOutSeconds = fadeOut;
            audioClipChanged = true;
        }

        const double sourceDurationSecondsActual =
            clip.source && clip.source->sampleRate > 0.0
                ? static_cast<double>(clip.source->numFrames()) / clip.source->sampleRate
                : 0.0;

        float trimOffset = static_cast<float>(clip.sourceOffsetSeconds);
        if (ImGui::SliderFloat("Trim offset (s)", &trimOffset, 0.0f, static_cast<float>(sourceDurationSecondsActual))) {
            clip.sourceOffsetSeconds = trimOffset;
            audioClipChanged = true;
        }
        bool hasTrimLength = clip.sourceLengthSeconds.has_value();
        if (ImGui::Checkbox("Limita lunghezza (trim)", &hasTrimLength)) {
            clip.sourceLengthSeconds =
                hasTrimLength ? std::optional<double>(std::max(0.0, sourceDurationSecondsActual - clip.sourceOffsetSeconds))
                              : std::nullopt;
            audioClipChanged = true;
        }
        if (hasTrimLength) {
            float trimLength = static_cast<float>(clip.sourceLengthSeconds.value_or(0.0));
            const float maxLength = static_cast<float>(std::max(0.0, sourceDurationSecondsActual - clip.sourceOffsetSeconds));
            if (ImGui::SliderFloat("Trim lunghezza (s)", &trimLength, 0.0f, maxLength)) {
                clip.sourceLengthSeconds = trimLength;
                audioClipChanged = true;
            }
        }

        ImGui::TextUnformatted(
            "Forma d'onda sorgente: clicca per aggiungere un marker di warp, trascina per spostarlo, click destro "
            "per rimuoverlo.");
        const bool markersChanged = waveformView_.drawEditable(
            clip.source.get(), sourceDurationSecondsActual, tempoMap.point(0).bpm, selectedClipWarpMarkers_);
        audioClipChanged |= markersChanged;

        if (markersChanged) {
            // Commit the editable list back into the real WarpMarkerTrack in
            // one step via setMarkers(), which sorts once rather than
            // re-sorting between individual per-index
            // moveMarker()/insertMarker() calls — the latter corrupted
            // marker data as soon as a drag crossed two markers' order
            // (moveMarker()'s own re-sort shifted what a subsequent index
            // referred to). See WarpMarkerTrack::setMarkers()'s own doc
            // comment. Only recommitted when drawEditable() actually
            // changed something — same "precise, not every frame" reasoning
            // as audioClipChanged above; committing unconditionally cost
            // nothing on its own, but doing it right next to the dirty flag
            // it feeds keeps both under one condition instead of two.
            std::vector<WarpMarker> committedMarkers;
            committedMarkers.reserve(selectedClipWarpMarkers_.size());
            for (const auto& marker : selectedClipWarpMarkers_) {
                committedMarkers.push_back(WarpMarker{marker.audioTimeSeconds, marker.beatPosition});
            }
            clip.warpMarkers.setMarkers(std::move(committedMarkers));
        }

        ImGui::EndChild();

        if (audioClipChanged) {
            track.dirty = true;
        }
    }

    ImGui::EndChild();  // clip_editor

    if (closeRequested) {
        selection_.reset();
    }
}

void ArrangementView::ensureEngineLoaded(PlaybackEngine& engine, const TempoMap& tempoMap) {
    if (engine.isLoaded()) {
        return;
    }
    // Deliberately empty: real tracks/clips always arrive afterward through
    // syncDirtyTracks()'s incremental calls (every ArrangementTrack starts
    // dirty, so the very next sync pass wires in whatever already exists in
    // `tracks` at startup) — see this class's own doc comment for why
    // there is only ever this one wiring path.
    const Project empty{.name = "Arrangement", .tracks = {}};
    if (engine.loadProject(empty, tempoMap, timeSignatureMap_)) {
        // A freshly opened AudioEngine always starts with loop state
        // disabled/empty (see PlaybackEngine::loadProject()'s own doc
        // comment) — reapply this view's own state so it isn't silently
        // dropped the one time this actually runs.
        engine.setLoopRegion(loopStartSeconds_, loopEndSeconds_);
        engine.setLoopEnabled(loopEnabled_);
    } else {
        statusMessage_ = "Errore: " + engine.lastError();
    }
}

void ArrangementView::syncDirtyTracks(std::vector<ArrangementTrack>& tracks, PlaybackEngine& engine) {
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
        // Unconditionally retires and re-adds every clip in this track —
        // see ArrangementTrack::dirty's own comment for why this (rather
        // than a precise per-clip diff) is the correct-by-construction
        // choice here.
        if (track.kind == TrackKind::Audio) {
            for (ArrangementClip& clip : track.clips) {
                if (clip.wiredNode.has_value()) {
                    engine.removeClipNode(*track.wiredChannel, *clip.wiredNode);
                }
                clip.wiredNode = engine.addAudioClipNode(*track.wiredChannel, clip.clip);
            }
        } else {
            for (ArrangementMidiClip& clip : track.midiClips) {
                if (clip.wiredNode.has_value()) {
                    engine.removeClipNode(*track.wiredChannel, *clip.wiredNode);
                }
                clip.wiredNode = engine.addMidiClipNode(*track.wiredChannel, clip.clip);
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
        statusMessage_ = "Sincronizzato.";
    } else {
        statusMessage_ = "Errore: " + engine.lastError();
    }
}

void ArrangementView::pasteClipboard(std::vector<ArrangementTrack>& tracks, const PlaybackEngine& engine,
                                      const TempoMap& tempoMap) {
    if (!clipboard_.has_value() || tracks.empty()) {
        return;
    }
    // Falls back to track 0 if the source track was since removed — pasting
    // nowhere would silently drop the clipboard's content, which is worse
    // than landing somewhere the user can immediately see and move.
    const std::size_t targetTrackIndex = clipboard_->sourceTrackIndex < tracks.size() ? clipboard_->sourceTrackIndex : 0;
    ArrangementTrack& targetTrack = tracks[targetTrackIndex];
    if ((targetTrack.kind == TrackKind::Midi) != clipboard_->isMidi) {
        statusMessage_ = "Impossibile incollare: la traccia di origine non e' piu' dello stesso tipo (audio/MIDI).";
        return;
    }

    const double playheadSeconds =
        engine.isLoaded() ? static_cast<double>(engine.playheadFrames()) / engine.sampleRate() : 0.0;

    if (clipboard_->isMidi) {
        ArrangementMidiClip pasted = clipboard_->midiClip;
        pasted.wiredNode.reset();  // a pasted clip is a new node, not the copied one's
        pasted.clip.startPositionBeats = tempoMap.secondsToBeat(playheadSeconds);
        targetTrack.midiClips.push_back(std::move(pasted));
        selection_ = Selection{targetTrackIndex, targetTrack.midiClips.size() - 1};
    } else {
        ArrangementClip pasted = clipboard_->audioClip;
        pasted.wiredNode.reset();
        pasted.clip.startPositionSeconds = playheadSeconds;
        targetTrack.clips.push_back(std::move(pasted));
        selection_ = Selection{targetTrackIndex, targetTrack.clips.size() - 1};
    }
    targetTrack.dirty = true;
    statusMessage_ = "Clip incollata.";
}

}  // namespace daw::gui::arrangement
