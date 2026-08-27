// Fase 14 (scope ridotto): piano roll + mixer view + clip/waveform editor
// minimi. A differenza di tools/gui_debug (ad-hoc, fuori dall'architettura
// a fasi), questo eseguibile vive sotto src/gui/ seguendo la struttura di
// cartelle già prevista per la GUI reale — ma resta volutamente ridotto
// (niente editor/timeline/inspector/browser, niente automazione: Fase 13 è
// stata saltata per scelta esplicita dell'utente). Vedi ARCHITECTURE.md
// Fase 14 per le decisioni e i limiti dichiarati.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "core/clip/audio_clip.hpp"
#include "core/clip/audio_sample_buffer.hpp"
#include "core/looping/loop_region.hpp"
#include "core/midi/groove_template.hpp"
#include "core/midi/midi_clip.hpp"
#include "core/midi/midi_quantizer.hpp"
#include "core/tempo/tempo_map.hpp"
#include "gui/backend/clip_playback_controller.hpp"
#include "gui/backend/midi_playback_controller.hpp"
#include "gui/browser/file_browser_view.hpp"
#include "gui/inspector/note_inspector_view.hpp"
#include "gui/mixer/mixer_view.hpp"
#include "gui/pianoroll/piano_roll_view.hpp"
#include "gui/waveform_editor/waveform_view.hpp"
#include "infrastructure/filesystem/wav_file.hpp"

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::looping::LoopRegion;
using daw::core::looping::LoopSyncMode;
using daw::core::midi::GrooveTemplate;
using daw::core::midi::MidiClip;
using daw::core::midi::QuantizeSettings;
using daw::core::tempo::TempoCurveType;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TempoPoint;
using daw::gui::backend::ClipPlaybackController;
using daw::gui::backend::MidiPlaybackController;
using daw::gui::browser::FileBrowserView;
using daw::gui::inspector::NoteInspectorView;
using daw::gui::mixer::MixerView;
using daw::gui::pianoroll::PianoRollGridSettings;
using daw::gui::pianoroll::PianoRollView;
using daw::gui::waveform_editor::EditableWarpMarker;
using daw::gui::waveform_editor::WaveformView;

namespace {

constexpr double kClipSourceSampleRate = 44100.0;

// Native "Open" dialog. No parent HWND (this app runs in the console
// subsystem, see src/CMakeLists.txt) — a minor cosmetic gap, not a
// functional one. Duplicated from tools/gui_debug/main.cpp: a ~20-line
// Win32 call, unlike the WAV parser (loadWavFile), isn't worth extracting
// into shared infrastructure.
std::string openWavFileDialog() {
    wchar_t fileBuffer[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter = L"WAV files\0*.wav\0All files\0*.*\0";
    ofn.lpstrFile = fileBuffer;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn) == 0) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, fileBuffer, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string result(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, fileBuffer, -1, result.data(), size, nullptr, nullptr);
    return result;
}

struct ClipEditorState {
    float toneFrequencyHz{440.0f};
    float sourceDurationSeconds{2.0f};
    float bpm{120.0f};
    bool warpEnabled{true};
    bool loopClip{true};
    float gainDb{-6.0f};
    std::vector<EditableWarpMarker> warpMarkers{{0.0, 0.0}, {2.0, 4.0}};
    std::string loadedFilePath;  // empty = synthetic tone

    std::shared_ptr<AudioSampleBuffer> sourceBuffer;
    double sourceDurationSecondsActual{0.0};
    bool markersNeedReset{false};
};

}  // namespace

int main() {
    if (glfwInit() == GLFW_FALSE) {
        std::fprintf(stderr, "glfwInit failed\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1100, 780, "DAW 2026 (Fase 14, minimo)", nullptr, nullptr);
    if (window == nullptr) {
        std::fprintf(stderr, "glfwCreateWindow failed\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // --- Piano roll + mixer state ---
    const PianoRollGridSettings gridSettings;  // defaults: see piano_roll_grid.hpp
    MidiClip midiClip;
    midiClip.name = "Piano Roll";
    midiClip.loopEnabled = true;
    midiClip.loopRegion =
        LoopRegion{.startPosition = 0.0, .endPosition = gridSettings.visibleBeats, .mode = LoopSyncMode::BeatSync};
    PianoRollView pianoRollView(gridSettings);
    NoteInspectorView noteInspector;
    MixerView mixerView;
    MidiPlaybackController midiAudio;
    float swingPercent = 50.0f;
    std::string midiStatusMessage = "Clicca sulla griglia per aggiungere una nota.";

    // --- Clip/waveform editor state ---
    ClipEditorState clipEditor;
    WaveformView waveformView;
    FileBrowserView fileBrowser(std::filesystem::current_path());
    ClipPlaybackController clipAudio;
    std::string clipStatusMessage = "Not rendered yet - click Render.";

    const auto rebuildClipSource = [&]() {
        if (clipEditor.loadedFilePath.empty()) {
            auto buffer = std::make_shared<AudioSampleBuffer>();
            buffer->sampleRate = kClipSourceSampleRate;
            const auto numFrames =
                static_cast<std::size_t>(static_cast<double>(clipEditor.sourceDurationSeconds) * kClipSourceSampleRate);
            buffer->channels.assign(2, std::vector<float>(numFrames));
            for (std::size_t i = 0; i < numFrames; ++i) {
                const double sample = std::sin(2.0 * std::numbers::pi * static_cast<double>(clipEditor.toneFrequencyHz) *
                                                static_cast<double>(i) / kClipSourceSampleRate);
                buffer->channels[0][i] = static_cast<float>(sample);
                buffer->channels[1][i] = static_cast<float>(sample);
            }
            clipEditor.sourceBuffer = buffer;
        } else {
            auto buffer = std::make_shared<AudioSampleBuffer>();
            std::string loadError;
            if (!daw::infrastructure::filesystem::loadWavFile(clipEditor.loadedFilePath, *buffer, loadError)) {
                clipStatusMessage = "Failed to load '" + clipEditor.loadedFilePath + "': " + loadError;
                return;
            }
            clipEditor.sourceBuffer = buffer;
        }

        clipEditor.sourceDurationSecondsActual = clipEditor.sourceBuffer->sampleRate > 0.0
                                                       ? static_cast<double>(clipEditor.sourceBuffer->numFrames()) /
                                                             clipEditor.sourceBuffer->sampleRate
                                                       : 0.0;
        if (clipEditor.markersNeedReset) {
            clipEditor.warpMarkers = {{0.0, 0.0},
                                       {clipEditor.sourceDurationSecondsActual,
                                        clipEditor.sourceDurationSecondsActual * static_cast<double>(clipEditor.bpm) /
                                            60.0}};
            clipEditor.markersNeedReset = false;
        }
    };

    const auto renderClip = [&]() {
        rebuildClipSource();
        if (!clipEditor.sourceBuffer) {
            return;
        }

        AudioClip clip;
        clip.source = clipEditor.sourceBuffer;
        clip.startPositionSeconds = 0.0;
        clip.warpEnabled = clipEditor.warpEnabled;
        clip.loopEnabled = clipEditor.loopClip;
        clip.loopRegion = daw::core::looping::LoopRegion{
            .startPosition = 0.0, .endPosition = clipEditor.sourceDurationSecondsActual, .mode = LoopSyncMode::FreeSync};

        if (!clipEditor.warpMarkers.empty()) {
            clip.warpMarkers.moveMarker(
                0, daw::core::warping::WarpMarker{clipEditor.warpMarkers[0].audioTimeSeconds,
                                                    clipEditor.warpMarkers[0].beatPosition});
        }
        if (clipEditor.warpMarkers.size() > 1) {
            clip.warpMarkers.moveMarker(
                1, daw::core::warping::WarpMarker{clipEditor.warpMarkers[1].audioTimeSeconds,
                                                    clipEditor.warpMarkers[1].beatPosition});
        }
        for (std::size_t i = 2; i < clipEditor.warpMarkers.size(); ++i) {
            clip.warpMarkers.insertMarker(daw::core::warping::WarpMarker{clipEditor.warpMarkers[i].audioTimeSeconds,
                                                                           clipEditor.warpMarkers[i].beatPosition});
        }

        TempoMap tempoMap;
        tempoMap.movePoint(0, TempoPoint{0.0, static_cast<double>(clipEditor.bpm), TempoCurveType::Jump});

        // Mutual exclusion: only one RtAudioDeviceIO stream at a time (see
        // ARCHITECTURE.md Fase 14, terza parte, decisione 4).
        if (midiAudio.isPlaying()) {
            midiAudio.stop();
            midiStatusMessage = "Fermato (Clip Editor ha preso il device audio).";
        }

        if (clipAudio.render(clip, tempoMap, clipEditor.gainDb)) {
            clipStatusMessage = "Rendered. Device open, ready to play.";
        } else {
            clipStatusMessage = "Errore: " + clipAudio.lastError();
        }
    };

    rebuildClipSource();

    while (glfwWindowShouldClose(window) == GLFW_FALSE) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("DAW 2026", nullptr,
                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);

        if (ImGui::BeginTabBar("MainTabs")) {
            if (ImGui::BeginTabItem("Piano Roll")) {
                if (ImGui::Button(midiAudio.isPlaying() ? "Stop" : "Play")) {
                    if (midiAudio.isPlaying()) {
                        midiAudio.stop();
                        midiStatusMessage = "Fermato.";
                    } else {
                        // Mutual exclusion: see renderClip()'s own note above.
                        if (clipAudio.isPlaying()) {
                            clipAudio.stop();
                            clipStatusMessage = "Fermato (Piano Roll ha preso il device audio).";
                        }
                        if (midiAudio.play(midiClip)) {
                            midiStatusMessage =
                                "In riproduzione (loop). Le modifiche fatte ora si sentiranno al prossimo Play.";
                        } else {
                            midiStatusMessage = "Errore: " + midiAudio.lastError();
                        }
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Quantize")) {
                    daw::core::midi::quantizeNotes(
                        midiClip.notes, QuantizeSettings{.gridResolutionBeats = gridSettings.gridResolutionBeats,
                                                          .strengthPercent = 100.0f});
                    midiStatusMessage = "Note quantizzate alla griglia.";
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120.0f);
                ImGui::SliderFloat("Swing %", &swingPercent, 50.0f, 75.0f);
                ImGui::SameLine();
                if (ImGui::Button("Applica Swing")) {
                    daw::core::midi::applyGroove(
                        midiClip.notes, GrooveTemplate::makeSwing(gridSettings.gridResolutionBeats, swingPercent));
                    midiStatusMessage = "Swing applicato.";
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancella tutto")) {
                    midiClip.notes.clear();
                    midiStatusMessage = "Note cancellate.";
                }

                ImGui::TextUnformatted(midiStatusMessage.c_str());
                ImGui::Spacing();

                constexpr float kRightPanelWidth = 220.0f;
                constexpr float kInspectorPanelHeight = 150.0f;
                ImGui::BeginChild("piano_roll_panel", ImVec2(-kRightPanelWidth, 0));
                pianoRollView.draw(midiClip);
                ImGui::EndChild();

                ImGui::SameLine();

                ImGui::BeginChild("right_panel", ImVec2(0, 0));
                ImGui::TextUnformatted("Inspector");
                ImGui::Separator();
                ImGui::BeginChild("inspector_panel", ImVec2(0, kInspectorPanelHeight));
                noteInspector.draw(midiClip.notes, pianoRollView.selectedNoteIndex());
                ImGui::EndChild();

                ImGui::Spacing();
                ImGui::TextUnformatted("Mixer");
                ImGui::Separator();
                ImGui::BeginChild("mixer_panel", ImVec2(0, 0));
                mixerView.draw(midiAudio);
                ImGui::EndChild();
                ImGui::EndChild();

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Clip Editor")) {
                constexpr float kBrowserPanelWidth = 220.0f;
                ImGui::BeginChild("browser_panel", ImVec2(kBrowserPanelWidth, 0));
                ImGui::TextUnformatted("Browser (WAV)");
                ImGui::Separator();
                if (const auto pickedFile = fileBrowser.draw(); pickedFile.has_value()) {
                    clipEditor.loadedFilePath = pickedFile->string();
                    clipEditor.markersNeedReset = true;
                }
                ImGui::EndChild();

                ImGui::SameLine();
                ImGui::BeginChild("clip_editor_panel", ImVec2(0, 0));

                if (ImGui::Button("Load WAV...")) {
                    std::string path = openWavFileDialog();
                    if (!path.empty()) {
                        clipEditor.loadedFilePath = path;
                        clipEditor.markersNeedReset = true;
                    }
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(clipEditor.loadedFilePath.empty());
                if (ImGui::Button("Usa tono sintetico")) {
                    clipEditor.loadedFilePath.clear();
                    clipEditor.markersNeedReset = true;
                }
                ImGui::EndDisabled();
                if (!clipEditor.loadedFilePath.empty()) {
                    ImGui::TextWrapped("Source file: %s", clipEditor.loadedFilePath.c_str());
                }

                ImGui::BeginDisabled(!clipEditor.loadedFilePath.empty());
                ImGui::SliderFloat("Tone frequency (Hz)", &clipEditor.toneFrequencyHz, 55.0f, 2000.0f);
                ImGui::SliderFloat("Source duration (s)", &clipEditor.sourceDurationSeconds, 0.05f, 6.0f);
                ImGui::EndDisabled();

                ImGui::SliderFloat("Tempo (BPM)", &clipEditor.bpm, 40.0f, 220.0f);
                ImGui::Checkbox("Warp enabled", &clipEditor.warpEnabled);
                ImGui::SameLine();
                ImGui::Checkbox("Loop", &clipEditor.loopClip);
                ImGui::SliderFloat("Gain (dB)", &clipEditor.gainDb, -48.0f, 6.0f);

                ImGui::TextUnformatted(
                    "Forma d'onda sorgente: clicca per aggiungere un marker di warp, trascina per spostarlo, "
                    "click destro per rimuoverlo.");
                waveformView.drawEditable(clipEditor.sourceBuffer.get(), clipEditor.sourceDurationSecondsActual,
                                           clipEditor.bpm, clipEditor.warpMarkers);

                if (ImGui::Button("Render")) {
                    renderClip();
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(!clipAudio.isDeviceOpen());
                if (ImGui::Button("Play")) {
                    if (midiAudio.isPlaying()) {
                        midiAudio.stop();
                        midiStatusMessage = "Fermato (Clip Editor ha preso il device audio).";
                    }
                    clipAudio.play();
                }
                ImGui::SameLine();
                if (ImGui::Button("Stop")) {
                    clipAudio.stop();
                }
                ImGui::EndDisabled();

                ImGui::TextWrapped("%s", clipStatusMessage.c_str());

                const auto renderedBuffer = clipAudio.renderedBuffer();
                const double renderedDurationSeconds =
                    renderedBuffer ? static_cast<double>(renderedBuffer->numFrames()) / clipAudio.sampleRate() : 0.0;
                ImGui::Text("Rendered (post-warp), %.3fs, red line = playhead:", renderedDurationSeconds);
                waveformView.drawReadOnly(renderedBuffer.get(), renderedDurationSeconds,
                                           static_cast<double>(clipAudio.playheadFrames()) / clipAudio.sampleRate(),
                                           clipAudio.isPlaying());

                ImGui::EndChild();

                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::End();

        int displayWidth = 0;
        int displayHeight = 0;
        glfwGetFramebufferSize(window, &displayWidth, &displayHeight);
        glViewport(0, 0, displayWidth, displayHeight);
        glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    midiAudio.stop();
    clipAudio.stop();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
