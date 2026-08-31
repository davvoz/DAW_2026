#include "gui/arrangement/clip_editor_panel.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/clip/audio_clip.hpp"
#include "core/midi/groove_template.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/midi/midi_quantizer.hpp"
#include "core/warping/warp_marker_track.hpp"
#include "gui/backend/playback_engine.hpp"
#include "gui/common/plugin_editor_window.hpp"
#include "gui/common/win32_file_dialog.hpp"
#include "gui/inspector/note_inspector_view.hpp"
#include "gui/pianoroll/piano_roll_view.hpp"
#include "gui/arrangement/utf8_path.hpp"
#include "gui/waveform_editor/waveform_view.hpp"
#include "infrastructure/filesystem/wav_file.hpp"

namespace daw::gui::arrangement {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::midi::MidiClip;
using daw::core::tempo::TempoMap;
using daw::core::warping::WarpMarker;
using daw::core::warping::WarpMode;
using daw::gui::backend::PlaybackEngine;

namespace {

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

class MidiClipEditorPanel final : public IClipEditorPanel {
public:
    bool draw(ArrangementTrack& track, std::size_t clipIndex, bool selectionChanged, PlaybackEngine& engine,
              const TempoMap& tempoMap, ProjectState& projectState) override {
        MidiClip& clip = track.midiClips[clipIndex].clip;
        if (selectionChanged) {
            pianoRollView_ = daw::gui::pianoroll::PianoRollView(pianoRollView_.settings());
            // The instrument instance behind a MIDI clip's wired node is specific to that clip
            // (each clip gets its own hosted plugin instance, not shared per track) -- carrying an
            // editor window over to a newly selected clip would show the wrong plugin's UI.
            instrumentEditorWindow_.close();
        }
        ImGui::Text("Clip MIDI \"%s\" (traccia \"%s\")", clip.name.c_str(), track.name.c_str());

        if (track.instrument.has_value() && track.midiClips[clipIndex].wiredNode.has_value()) {
            if (auto* instrumentInstance = engine.pluginInstance(*track.midiClips[clipIndex].wiredNode);
                instrumentInstance != nullptr && instrumentInstance->hasEditor()) {
                ImGui::SameLine();
                if (ImGui::SmallButton("Apri interfaccia plugin")) {
                    instrumentEditorWindow_.open(*instrumentInstance, std::string(instrumentInstance->name()));
                }
            }
        }

        if (ImGui::Button("Quantizza")) {
            daw::core::midi::quantizeNotes(
                clip.notes, daw::core::midi::QuantizeSettings{
                                 .gridResolutionBeats = pianoRollView_.settings().gridResolutionBeats,
                                 .strengthPercent = 100.0f});
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("Swing %", &projectState.swingPercent, 50.0f, 75.0f);
        ImGui::SameLine();
        if (ImGui::Button("Applica Swing")) {
            daw::core::midi::applyGroove(
                clip.notes, daw::core::midi::GrooveTemplate::makeSwing(pianoRollView_.settings().gridResolutionBeats,
                                                                        projectState.swingPercent));
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancella note")) {
            clip.notes.clear();
        }
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &clip.loopEnabled);

        const std::optional<double> playheadSongBeats =
            engine.isLoaded() ? std::optional<double>(tempoMap.secondsToBeat(
                                     static_cast<double>(engine.playheadFrames()) / engine.sampleRate()))
                               : std::nullopt;

        constexpr float kRightPanelWidth = 220.0f;
        ImGui::BeginChild("piano_roll_panel", ImVec2(-kRightPanelWidth, 0));
        pianoRollView_.draw(clip, projectState.timeSignatureMap, playheadSongBeats);
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("note_inspector_panel", ImVec2(0, 0));
        ImGui::TextUnformatted("Inspector");
        ImGui::Separator();
        noteInspector_.draw(clip.notes, pianoRollView_.selectedNoteIndex());
        ImGui::EndChild();

        // Matches the original ArrangementView::drawSelectedClipEditor, which unconditionally
        // marked the track dirty whenever the MIDI editor was open (rather than tracking a
        // per-field changed flag the way the audio editor does below).
        return true;
    }

private:
    daw::gui::pianoroll::PianoRollView pianoRollView_;
    daw::gui::inspector::NoteInspectorView noteInspector_;
    daw::gui::common::PluginEditorWindow instrumentEditorWindow_;
};

class AudioClipEditorPanel final : public IClipEditorPanel {
public:
    bool draw(ArrangementTrack& track, std::size_t clipIndex, bool selectionChanged, PlaybackEngine& engine,
              const TempoMap& tempoMap, ProjectState& projectState) override {
        AudioClip& clip = track.clips[clipIndex].clip;
        std::string& label = track.clips[clipIndex].label;
        std::string& sourcePath = track.clips[clipIndex].sourcePath;
        if (selectionChanged) {
            selectedClipWarpMarkers_.clear();
            for (std::size_t i = 0; i < clip.warpMarkers.numMarkers(); ++i) {
                const auto& marker = clip.warpMarkers.marker(i);
                selectedClipWarpMarkers_.push_back({marker.audioTimeSeconds, marker.beatPosition});
            }
        }

        ImGui::Text("Clip audio \"%s\" (traccia \"%s\")", label.c_str(), track.name.c_str());

        ImGui::BeginChild("clip_detail_panel", ImVec2(0, 250.0f));

        bool audioClipChanged = false;

        if (ImGui::Button("Load WAV...")) {
            const std::string path = daw::gui::common::openWavFileDialog();
            if (!path.empty()) {
                auto buffer = std::make_shared<AudioSampleBuffer>();
                std::string loadError;
                if (daw::infrastructure::filesystem::loadWavFile(path, *buffer, loadError)) {
                    clip.source = buffer;
                    label = utf8PathStem(path);
                    sourcePath = path;
                    audioClipChanged = true;
                }
            }
        }

        audioClipChanged |= ImGui::Checkbox("Warp enabled", &clip.warpEnabled);
        ImGui::SameLine();
        audioClipChanged |= ImGui::Checkbox("Loop", &clip.loopEnabled);

        ImGui::BeginDisabled(!clip.warpEnabled);
        int warpModeIndex = warpModeToComboIndex(clip.warpMarkers.stretchMode);
        if (ImGui::Combo("Warp mode", &warpModeIndex, kWarpModeLabels.data(),
                          static_cast<int>(kWarpModeLabels.size()))) {
            clip.warpMarkers.stretchMode = comboIndexToWarpMode(warpModeIndex);
            audioClipChanged = true;
        }
        ImGui::EndDisabled();

        // Available in normal (non-warp) mode too: transposes the clip without changing its duration.
        float pitchSemitones = static_cast<float>(clip.pitchSemitones);
        if (ImGui::SliderFloat("Transpose (semitoni)", &pitchSemitones, -24.0f, 24.0f)) {
            clip.pitchSemitones = pitchSemitones;
            audioClipChanged = true;
        }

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
        if (ImGui::SliderFloat("Trim offset (s)", &trimOffset, 0.0f,
                                static_cast<float>(sourceDurationSecondsActual))) {
            clip.sourceOffsetSeconds = trimOffset;
            audioClipChanged = true;
        }
        bool hasTrimLength = clip.sourceLengthSeconds.has_value();
        if (ImGui::Checkbox("Limita lunghezza (trim)", &hasTrimLength)) {
            clip.sourceLengthSeconds = hasTrimLength
                                            ? std::optional<double>(std::max(
                                                  0.0, sourceDurationSecondsActual - clip.sourceOffsetSeconds))
                                            : std::nullopt;
            audioClipChanged = true;
        }
        if (hasTrimLength) {
            float trimLength = static_cast<float>(clip.sourceLengthSeconds.value_or(0.0));
            const float maxLength =
                static_cast<float>(std::max(0.0, sourceDurationSecondsActual - clip.sourceOffsetSeconds));
            if (ImGui::SliderFloat("Trim lunghezza (s)", &trimLength, 0.0f, maxLength)) {
                clip.sourceLengthSeconds = trimLength;
                audioClipChanged = true;
            }
        }

        ImGui::TextUnformatted(
            "Forma d'onda sorgente: clicca per aggiungere un marker di warp, trascina per spostarlo, click destro "
            "per rimuoverlo.");
        const std::optional<double> playheadSongBeats =
            engine.isLoaded() ? std::optional<double>(tempoMap.secondsToBeat(
                                     static_cast<double>(engine.playheadFrames()) / engine.sampleRate()))
                               : std::nullopt;
        const double clipStartPositionBeats = tempoMap.secondsToBeat(clip.startPositionSeconds);
        const bool markersChanged = waveformView_.drawEditable(
            clip.source.get(), sourceDurationSecondsActual, tempoMap.point(0).bpm, selectedClipWarpMarkers_,
            projectState.timeSignatureMap, clipStartPositionBeats, playheadSongBeats);
        audioClipChanged |= markersChanged;

        if (markersChanged) {
            std::vector<WarpMarker> committedMarkers;
            committedMarkers.reserve(selectedClipWarpMarkers_.size());
            for (const auto& marker : selectedClipWarpMarkers_) {
                committedMarkers.push_back(WarpMarker{marker.audioTimeSeconds, marker.beatPosition});
            }
            clip.warpMarkers.setMarkers(std::move(committedMarkers));
        }

        ImGui::EndChild();

        return audioClipChanged;
    }

private:
    daw::gui::waveform_editor::WaveformView waveformView_;
    std::vector<daw::gui::waveform_editor::EditableWarpMarker> selectedClipWarpMarkers_;
};

}  // namespace

std::unique_ptr<IClipEditorPanel> makeAudioClipEditorPanel() { return std::make_unique<AudioClipEditorPanel>(); }
std::unique_ptr<IClipEditorPanel> makeMidiClipEditorPanel() { return std::make_unique<MidiClipEditorPanel>(); }

}
