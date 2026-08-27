// Ad-hoc debug/status tool for Fase 9 (Clip Engine). NOT the project's real
// GUI (that's src/gui/, Fase 14 — scoped to a minimal piano roll so far) —
// this window exists only so the engine built so far can be seen and heard
// while still under Design Review, using the real
// prepareClipBuffer()/ClipPlayerNode()/GraphEngine()/RtAudioDeviceIO()
// path, not a mock. See tools/CMakeLists.txt.
//
// One documented shortcut: AudioEngine (application/audio_engine.cpp)
// currently always passes a default TransportSnapshot{} to GraphEngine, a
// placeholder until a future ProjectManager unifies it with Transport (see
// ARCHITECTURE.md Fase 9, decisione 4). That means AudioEngine itself can't
// yet drive continuous clip playback. This tool drives GraphEngine directly
// instead, tracking its own playhead exactly the way that future owner
// eventually will — the same substitution, made early, only so this window
// can produce real, moving audio.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "application/graph_engine.hpp"
#include "core/audio_io/i_audio_device_io.hpp"
#include "core/clip/audio_clip.hpp"
#include "core/graph/nodes/clip_player_node.hpp"
#include "core/graph/nodes/gain_node.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/clip/clip_renderer.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"
#include "infrastructure/audio_io/rt_audio_device_io.hpp"
#include "infrastructure/filesystem/wav_file.hpp"

namespace {

constexpr double kSampleRate = 44100.0;

// Drives GraphEngine with its own playhead (see file header comment) and
// exposes it to the GUI thread. onAudioBlock() runs on the real-time audio
// thread: no allocation, no lock — only relaxed atomics, the same
// realtime-safety contract every other IAudioCallback in this codebase
// follows.
class DebugAudioCallback final : public daw::core::audio_io::IAudioCallback {
public:
    explicit DebugAudioCallback(daw::application::GraphEngine& graphEngine) : graphEngine_(graphEngine) {}

    void onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept override {
        if (!playing_.load(std::memory_order_relaxed)) {
            for (float* channel : outputs) {
                std::fill(channel, channel + numFrames, 0.0f);
            }
            return;
        }
        const auto frames = playheadFrames_.load(std::memory_order_relaxed);
        daw::core::graph::TransportSnapshot transport;
        transport.positionSeconds = static_cast<double>(frames) / kSampleRate;
        graphEngine_.processBlock(outputs, numFrames, transport);
        playheadFrames_.fetch_add(numFrames, std::memory_order_relaxed);
    }

    void play() noexcept {
        playheadFrames_.store(0, std::memory_order_relaxed);
        playing_.store(true, std::memory_order_relaxed);
    }
    void stop() noexcept {
        playing_.store(false, std::memory_order_relaxed);
        playheadFrames_.store(0, std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint64_t playheadFrames() const noexcept {
        return playheadFrames_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] bool isPlaying() const noexcept { return playing_.load(std::memory_order_relaxed); }

private:
    daw::application::GraphEngine& graphEngine_;
    std::atomic<std::uint64_t> playheadFrames_{0};
    std::atomic<bool> playing_{false};
};

// A warp marker being edited in the GUI, kept as plain doubles (not
// daw::core::warping::WarpMarker) so the UI list doesn't depend on
// WarpMarkerTrack's own storage/sorting until the user hits Render.
struct EditableWarpMarker {
    double audioTimeSeconds{0.0};
    double beatPosition{0.0};
};

struct UiState {
    float toneFrequencyHz{440.0f};
    float sourceDurationSeconds{2.0f};
    float bpm{120.0f};
    bool warpEnabled{true};
    bool loop{true};
    float gainDb{-6.0f};
    std::vector<EditableWarpMarker> warpMarkers;
    std::string loadedFilePath;  // empty = synthetic tone
};

// Native "Open" dialog. No parent HWND (this app runs in the console
// subsystem, see tools/CMakeLists.txt) — a minor cosmetic gap, not a
// functional one.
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

// Downsampled min/max waveform drawn into a fixed-height canvas. Shared by
// both the source (pre-warp) and rendered (post-warp) panels — the point
// is to see gross shape and alignment, not precise measurement, that's
// what the unit tests are for.
// `activeWidth` (<= canvasSize.x) is how many pixels the buffer's own
// duration occupies, relative to some shared reference duration (see
// drawTwoWaveformsToScale) — this is what makes a real time-stretch
// visible: two waveforms auto-fit independently to the same canvas width
// always look alike regardless of how much they were actually stretched,
// since each just gets squeezed/stretched to fill its own panel. Locking
// both to one pixels-per-second scale instead makes the shorter one
// visibly narrower.
void drawWaveformLine(const daw::core::clip::AudioSampleBuffer* buffer, ImVec2 canvasPos, ImVec2 canvasSize,
                       float activeWidth, ImU32 color) {
    if (buffer == nullptr || buffer->numFrames() == 0 || activeWidth <= 1.0f) return;
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const std::vector<float>& samples = buffer->channels[0];
    const std::size_t totalFrames = samples.size();
    const auto pixelWidth = static_cast<int>(std::min(activeWidth, canvasSize.x));
    const float midY = canvasPos.y + canvasSize.y * 0.5f;
    const float halfHeight = canvasSize.y * 0.48f;

    for (int px = 0; px < pixelWidth; ++px) {
        const auto startFrame =
            static_cast<std::size_t>(static_cast<double>(px) / pixelWidth * static_cast<double>(totalFrames));
        const auto endFrame =
            static_cast<std::size_t>(static_cast<double>(px + 1) / pixelWidth * static_cast<double>(totalFrames));
        bool any = false;
        float minSample = 0.0f;
        float maxSample = 0.0f;
        for (std::size_t frame = startFrame; frame < endFrame && frame < totalFrames; ++frame) {
            if (!any) {
                minSample = samples[frame];
                maxSample = samples[frame];
                any = true;
            } else {
                minSample = std::min(minSample, samples[frame]);
                maxSample = std::max(maxSample, samples[frame]);
            }
        }
        if (!any) continue;

        const float x = canvasPos.x + static_cast<float>(px);
        drawList->AddLine(ImVec2(x, midY - maxSample * halfHeight), ImVec2(x, midY - minSample * halfHeight), color);
    }
}

void drawCanvasFrame(ImVec2 canvasPos, ImVec2 canvasSize) {
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                             IM_COL32(20, 20, 24, 255));
    drawList->AddRect(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                       IM_COL32(80, 80, 90, 255));
}

// Vertical dashed-looking boundary + label marking where a shorter
// buffer's real content actually ends within a canvas scaled to a longer
// shared reference duration (see referenceDurationSeconds throughout this
// file) — without this, a buffer that's shorter than the reference just
// trails off into unlabeled empty canvas, which reads as "nothing more to
// see" rather than "this is genuinely all there is."
void drawEndBoundaryIfShorterThanCanvas(ImVec2 canvasPos, ImVec2 canvasSize, float activeWidth,
                                         double bufferDurationSeconds) {
    if (activeWidth >= canvasSize.x - 1.0f) return;
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float x = canvasPos.x + activeWidth;
    drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(150, 150, 160, 180));
    char label[32];
    std::snprintf(label, sizeof(label), "%.3fs", bufferDurationSeconds);
    drawList->AddText(ImVec2(x + 4.0f, canvasPos.y + 2.0f), IM_COL32(200, 200, 210, 255), label);
}

// Source (pre-warp) waveform with draggable warp-marker handles: dragging
// a marker's yellow line updates its audioTimeSeconds in place, clamped so
// it can never cross its neighbors (WarpMarkerTrack requires markers
// sorted by audio time). The effect on playback only appears after Render
// is clicked, same as every other parameter in this tool.
//
// `referenceDurationSeconds` is shared with the rendered-output panel
// (drawRenderedWaveform) so both are drawn at the same pixels-per-second
// scale: fitting each buffer independently to its own canvas width (the
// original approach) makes a real time-stretch invisible, since a 5-second
// clip stretched to 40 seconds would just get squeezed back to fill the
// same panel either way — the whole point of this side-by-side view is to
// make that stretch visible.
void drawSourceWaveformWithMarkers(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds,
                                    double referenceDurationSeconds, std::vector<EditableWarpMarker>& markers) {
    const ImVec2 canvasSize(ImGui::GetContentRegionAvail().x, 120.0f);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    drawCanvasFrame(canvasPos, canvasSize);
    const float activeWidth = referenceDurationSeconds > 0.0
                                   ? canvasSize.x * static_cast<float>(durationSeconds / referenceDurationSeconds)
                                   : canvasSize.x;
    drawWaveformLine(buffer, canvasPos, canvasSize, activeWidth, IM_COL32(120, 220, 150, 255));
    drawEndBoundaryIfShorterThanCanvas(canvasPos, canvasSize, activeWidth, durationSeconds);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImGui::PushID("markers");
    for (std::size_t i = 0; i < markers.size(); ++i) {
        const double fraction =
            referenceDurationSeconds > 0.0 ? markers[i].audioTimeSeconds / referenceDurationSeconds : 0.0;
        const float x = canvasPos.x + static_cast<float>(std::clamp(fraction, 0.0, 1.0)) * canvasSize.x;
        drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(255, 210, 60, 255),
                           2.0f);

        ImGui::PushID(static_cast<int>(i));
        ImGui::SetCursorScreenPos(ImVec2(x - 5.0f, canvasPos.y));
        ImGui::InvisibleButton("handle", ImVec2(10.0f, canvasSize.y));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && canvasSize.x > 0.0f) {
            const float mouseX = ImGui::GetIO().MousePos.x;
            const double newTime =
                static_cast<double>((mouseX - canvasPos.x) / canvasSize.x) * referenceDurationSeconds;
            const double minBound = (i == 0) ? 0.0 : markers[i - 1].audioTimeSeconds + 0.001;
            const double maxBound =
                (i + 1 < markers.size()) ? markers[i + 1].audioTimeSeconds - 0.001 : durationSeconds;
            markers[i].audioTimeSeconds = std::clamp(newTime, minBound, std::max(minBound, maxBound));
        }
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
            ImGui::SetTooltip("marker %d: t=%.3fs beat=%.3f", static_cast<int>(i), markers[i].audioTimeSeconds,
                               markers[i].beatPosition);
        }
        ImGui::PopID();
    }
    ImGui::PopID();

    ImGui::SetCursorScreenPos(ImVec2(canvasPos.x, canvasPos.y + canvasSize.y));
    ImGui::Dummy(canvasSize);
}

void drawRenderedWaveform(const daw::core::clip::AudioSampleBuffer* buffer, double durationSeconds,
                           double referenceDurationSeconds, std::uint64_t playheadFrames, bool playing) {
    const ImVec2 canvasSize(ImGui::GetContentRegionAvail().x, 130.0f);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    drawCanvasFrame(canvasPos, canvasSize);
    const float activeWidth = referenceDurationSeconds > 0.0
                                   ? canvasSize.x * static_cast<float>(durationSeconds / referenceDurationSeconds)
                                   : canvasSize.x;
    drawWaveformLine(buffer, canvasPos, canvasSize, activeWidth, IM_COL32(90, 200, 255, 255));
    drawEndBoundaryIfShorterThanCanvas(canvasPos, canvasSize, activeWidth, durationSeconds);

    if (playing && buffer != nullptr && buffer->numFrames() > 0) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const double fraction = std::min(1.0, static_cast<double>(playheadFrames) / static_cast<double>(buffer->numFrames()));
        const float x = canvasPos.x + static_cast<float>(fraction) * activeWidth;
        drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(255, 90, 90, 255));
    }

    ImGui::Dummy(canvasSize);
}

void drawProjectStatus() {
    static const char* kStatusText =
        "Fase 1  Audio I/O smoke test .......................... done\n"
        "Fase 2  Command/state queues, AudioEngine skeleton ..... done\n"
        "Fase 3  Audio graph engine (topo sort, buffer pool) .... done\n"
        "Fase 4  Warp markers, onset/BPM detection (offline) .... done\n"
        "Fase 5  ITimeStretchAlgorithm + SignalsmithTimeStretch . done\n"
        "Fase 6  Loop engine + equal-power crossfade ............ done\n"
        "Fase 7  Tempo Map + metronome scheduler ................ done\n"
        "Fase 8  Timeline markers + Transport .................... done\n"
        "Fase 9  Clip Engine (this tool) ........................ IN DESIGN REVIEW (round 5)\n"
        "         - prepareClipBuffer / ClipPlayerNode: implemented\n"
        "         - 29/31 relevant unit tests passing\n"
        "         - 2 open failures: Texture-mode short-duration level,\n"
        "           cross-instance render determinism\n"
        "         - known gap: AudioEngine doesn't feed a real timeline\n"
        "           position yet (no Transport wiring) - this tool works\n"
        "           around that by driving GraphEngine directly\n"
        "Fase 10+ Plugin Host, Mixer, Automation, Project I/O, GUI ... not started\n";
    ImGui::TextUnformatted(kStatusText);
}

}  // namespace

int main() {
    if (glfwInit() == GLFW_FALSE) {
        std::fprintf(stderr, "glfwInit failed\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(1100, 820, "DAW 2026 - Fase 9 Debug GUI", nullptr, nullptr);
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

    UiState ui;
    ui.warpMarkers = {{0.0, 0.0}, {static_cast<double>(ui.sourceDurationSeconds),
                                    static_cast<double>(ui.sourceDurationSeconds) * static_cast<double>(ui.bpm) / 60.0}};
    std::string statusMessage = "Not rendered yet - click Render.";
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> renderedBuffer;
    std::shared_ptr<const daw::core::clip::AudioSampleBuffer> currentSourceBuffer;
    double currentSourceDurationSeconds = static_cast<double>(ui.sourceDurationSeconds);
    bool markersNeedReset = false;
    std::unique_ptr<daw::application::GraphEngine> graphEngine;
    std::unique_ptr<DebugAudioCallback> callback;
    std::unique_ptr<daw::infrastructure::audio_io::RtAudioDeviceIO> deviceIO;

    auto rebuildAndRender = [&]() {
        if (deviceIO && deviceIO->isOpen()) {
            deviceIO->close();
        }
        callback.reset();
        graphEngine.reset();

        std::shared_ptr<daw::core::clip::AudioSampleBuffer> sourceBuffer;
        if (ui.loadedFilePath.empty()) {
            sourceBuffer = std::make_shared<daw::core::clip::AudioSampleBuffer>();
            sourceBuffer->sampleRate = kSampleRate;
            const auto numSourceFrames =
                static_cast<std::size_t>(static_cast<double>(ui.sourceDurationSeconds) * kSampleRate);
            sourceBuffer->channels.assign(2, std::vector<float>(numSourceFrames));
            for (std::size_t i = 0; i < numSourceFrames; ++i) {
                const double sample = std::sin(2.0 * std::numbers::pi * static_cast<double>(ui.toneFrequencyHz) *
                                                static_cast<double>(i) / kSampleRate);
                sourceBuffer->channels[0][i] = static_cast<float>(sample);
                sourceBuffer->channels[1][i] = static_cast<float>(sample);
            }
        } else {
            sourceBuffer = std::make_shared<daw::core::clip::AudioSampleBuffer>();
            std::string loadError;
            if (!daw::infrastructure::filesystem::loadWavFile(ui.loadedFilePath, *sourceBuffer, loadError)) {
                statusMessage = "Failed to load '" + ui.loadedFilePath + "': " + loadError;
                return;
            }
        }

        currentSourceBuffer = sourceBuffer;
        currentSourceDurationSeconds =
            sourceBuffer->sampleRate > 0.0 ? static_cast<double>(sourceBuffer->numFrames()) / sourceBuffer->sampleRate
                                            : 0.0;

        if (markersNeedReset) {
            ui.warpMarkers = {{0.0, 0.0}, {currentSourceDurationSeconds,
                                            currentSourceDurationSeconds * static_cast<double>(ui.bpm) / 60.0}};
            markersNeedReset = false;
        }

        daw::core::clip::AudioClip clip;
        clip.source = sourceBuffer;
        clip.startPositionSeconds = 0.0;
        clip.warpEnabled = ui.warpEnabled;

        daw::core::tempo::TempoMap tempoMap;
        tempoMap.movePoint(0, daw::core::tempo::TempoPoint{0.0, static_cast<double>(ui.bpm),
                                                             daw::core::tempo::TempoCurveType::Jump});

        clip.warpMarkers.moveMarker(
            0, daw::core::warping::WarpMarker{ui.warpMarkers[0].audioTimeSeconds, ui.warpMarkers[0].beatPosition});
        clip.warpMarkers.moveMarker(
            1, daw::core::warping::WarpMarker{ui.warpMarkers[1].audioTimeSeconds, ui.warpMarkers[1].beatPosition});
        for (std::size_t i = 2; i < ui.warpMarkers.size(); ++i) {
            clip.warpMarkers.insertMarker(
                daw::core::warping::WarpMarker{ui.warpMarkers[i].audioTimeSeconds, ui.warpMarkers[i].beatPosition});
        }

        daw::dsp::timestretch::SignalsmithTimeStretch stretch;
        renderedBuffer = daw::dsp::clip::prepareClipBuffer(clip, stretch, &tempoMap);

        const auto numChannels = static_cast<std::uint32_t>(renderedBuffer->numChannels());

        graphEngine = std::make_unique<daw::application::GraphEngine>(2048);
        auto clipNode = std::make_unique<daw::core::graph::nodes::ClipPlayerNode>(renderedBuffer, 0.0, ui.loop);
        auto gainNode =
            std::make_unique<daw::core::graph::nodes::GainNode>(numChannels, std::pow(10.0f, ui.gainDb / 20.0f));
        const auto clipId = graphEngine->addNode(std::move(clipNode));
        const auto gainId = graphEngine->addNode(std::move(gainNode));
        graphEngine->connect(clipId, gainId);
        graphEngine->setMaster(gainId);
        graphEngine->prepare(kSampleRate);
        if (!graphEngine->build()) {
            statusMessage = "Graph build failed: " + graphEngine->lastErrorMessage();
            graphEngine.reset();
            return;
        }

        callback = std::make_unique<DebugAudioCallback>(*graphEngine);

        deviceIO = std::make_unique<daw::infrastructure::audio_io::RtAudioDeviceIO>();
        daw::core::audio_io::StreamConfig config;
        config.numOutputChannels = numChannels;
        config.sampleRate = kSampleRate;
        config.bufferSizeFrames = 512;
        for (const auto& device : deviceIO->enumerateDevices()) {
            if (device.isDefaultOutput) {
                config.outputDeviceId = device.id;
                break;
            }
        }

        const double outputSeconds = static_cast<double>(renderedBuffer->numFrames()) / kSampleRate;
        if (!deviceIO->open(config, *callback)) {
            statusMessage = "Rendered " + std::to_string(renderedBuffer->numFrames()) + " frames (" +
                             std::to_string(outputSeconds) +
                             "s) but failed to open audio device: " + deviceIO->lastErrorMessage();
            return;
        }

        statusMessage = "Rendered " + std::to_string(renderedBuffer->numFrames()) + " frames (" +
                         std::to_string(outputSeconds) + "s @ " + std::to_string(static_cast<int>(kSampleRate)) +
                         " Hz). Device open, ready to play.";
    };

    rebuildAndRender();

    while (glfwWindowShouldClose(window) == GLFW_FALSE) {
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                              ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                              ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::Begin("Fase 9 - Clip Engine Debug", nullptr, windowFlags);

        ImGui::TextWrapped("Not the real GUI (that's Fase 14, not started). This window drives the actual "
                            "prepareClipBuffer / ClipPlayerNode / GraphEngine / RtAudioDeviceIO path so Fase 9 "
                            "can be seen and heard while it's still under Design Review.");
        ImGui::Separator();

        if (ImGui::Button("Load WAV...")) {
            std::string path = openWavFileDialog();
            if (!path.empty()) {
                ui.loadedFilePath = path;
                markersNeedReset = true;
            }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(ui.loadedFilePath.empty());
        if (ImGui::Button("Use synthetic tone instead")) {
            ui.loadedFilePath.clear();
            markersNeedReset = true;
        }
        ImGui::EndDisabled();
        if (!ui.loadedFilePath.empty()) {
            ImGui::TextWrapped("Source file: %s", ui.loadedFilePath.c_str());
        }

        ImGui::BeginDisabled(!ui.loadedFilePath.empty());
        ImGui::SliderFloat("Tone frequency (Hz)", &ui.toneFrequencyHz, 55.0f, 2000.0f);
        ImGui::SliderFloat("Source duration (s)", &ui.sourceDurationSeconds, 0.05f, 6.0f);
        ImGui::EndDisabled();

        ImGui::SliderFloat("Tempo (BPM)", &ui.bpm, 40.0f, 220.0f);
        ImGui::Checkbox("Warp enabled", &ui.warpEnabled);
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &ui.loop);
        ImGui::SliderFloat("Gain (dB)", &ui.gainDb, -48.0f, 6.0f);

        ImGui::Separator();
        ImGui::TextUnformatted("Warp markers (audio time -> beat) - drag the yellow lines on the waveform below, "
                                "or edit the numbers directly:");
        int markerToRemove = -1;
        for (std::size_t i = 0; i < ui.warpMarkers.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            auto t = static_cast<float>(ui.warpMarkers[i].audioTimeSeconds);
            auto b = static_cast<float>(ui.warpMarkers[i].beatPosition);
            ImGui::SetNextItemWidth(110.0f);
            if (ImGui::DragFloat("t (s)", &t, 0.01f, 0.0f, static_cast<float>(currentSourceDurationSeconds))) {
                ui.warpMarkers[i].audioTimeSeconds = t;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(110.0f);
            if (ImGui::DragFloat("beat", &b, 0.05f)) {
                ui.warpMarkers[i].beatPosition = b;
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(ui.warpMarkers.size() <= 2);
            if (ImGui::Button("Remove")) {
                markerToRemove = static_cast<int>(i);
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        if (markerToRemove >= 0) {
            ui.warpMarkers.erase(ui.warpMarkers.begin() + markerToRemove);
        }
        if (ImGui::Button("Add marker")) {
            const double t = currentSourceDurationSeconds * 0.5;
            const double b = t * static_cast<double>(ui.bpm) / 60.0;
            ui.warpMarkers.push_back({t, b});
            std::sort(ui.warpMarkers.begin(), ui.warpMarkers.end(),
                      [](const EditableWarpMarker& a, const EditableWarpMarker& c) {
                          return a.audioTimeSeconds < c.audioTimeSeconds;
                      });
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset markers to identity")) {
            ui.warpMarkers = {{0.0, 0.0}, {currentSourceDurationSeconds,
                                            currentSourceDurationSeconds * static_cast<double>(ui.bpm) / 60.0}};
        }

        const double renderedDurationSeconds =
            renderedBuffer ? static_cast<double>(renderedBuffer->numFrames()) / kSampleRate : 0.0;
        const double referenceDurationSeconds =
            std::max({currentSourceDurationSeconds, renderedDurationSeconds, 0.001});

        ImGui::Text("Source (pre-warp), %.3fs:", currentSourceDurationSeconds);
        drawSourceWaveformWithMarkers(currentSourceBuffer.get(), currentSourceDurationSeconds,
                                       referenceDurationSeconds, ui.warpMarkers);

        if (ImGui::Button("Render")) {
            const bool wasPlaying = callback && callback->isPlaying();
            rebuildAndRender();
            if (wasPlaying && callback) {
                callback->play();
            }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!deviceIO || !deviceIO->isOpen());
        if (ImGui::Button("Play")) {
            callback->play();
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            callback->stop();
        }
        ImGui::EndDisabled();

        ImGui::TextWrapped("%s", statusMessage.c_str());

        const double stretchRatio =
            currentSourceDurationSeconds > 0.0 ? renderedDurationSeconds / currentSourceDurationSeconds : 0.0;
        ImGui::Text("Rendered (post-warp), %.3fs (%.2fx the source), red line = playhead:", renderedDurationSeconds,
                    stretchRatio);
        drawRenderedWaveform(renderedBuffer.get(), renderedDurationSeconds, referenceDurationSeconds,
                              callback ? callback->playheadFrames() : 0, callback && callback->isPlaying());

        ImGui::Separator();
        ImGui::TextUnformatted("Project status (manually maintained snapshot):");
        drawProjectStatus();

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

    if (deviceIO && deviceIO->isOpen()) {
        deviceIO->close();
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
