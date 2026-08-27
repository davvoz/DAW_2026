#include "gui/waveform_editor/waveform_view.hpp"

#include <algorithm>
#include <cstddef>

#include <imgui.h>

#include "gui/waveform_editor/waveform_columns.hpp"

namespace daw::gui::waveform_editor {

using daw::core::clip::AudioSampleBuffer;

namespace {
constexpr float kCanvasHeight = 150.0f;

void drawCanvasFrame(ImDrawList* drawList, ImVec2 canvasPos, ImVec2 canvasSize) {
    drawList->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                             IM_COL32(20, 20, 24, 255));
    drawList->AddRect(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                       IM_COL32(80, 80, 90, 255));
}

void drawWaveform(const AudioSampleBuffer* buffer, ImDrawList* drawList, ImVec2 canvasPos, ImVec2 canvasSize,
                   ImU32 color) {
    if (buffer == nullptr || buffer->numFrames() == 0) {
        return;
    }
    const auto pixelWidth = static_cast<int>(canvasSize.x);
    const auto columns = computeWaveformColumns(buffer->channels[0], pixelWidth);
    const float midY = canvasPos.y + canvasSize.y * 0.5f;
    const float halfHeight = canvasSize.y * 0.48f;

    for (std::size_t px = 0; px < columns.size(); ++px) {
        const WaveformColumn& column = columns[px];
        if (!column.hasSamples) {
            continue;
        }
        const float x = canvasPos.x + static_cast<float>(px);
        drawList->AddLine(ImVec2(x, midY - column.maxSample * halfHeight), ImVec2(x, midY - column.minSample * halfHeight),
                           color);
    }
}
}  // namespace

void WaveformView::drawEditable(const AudioSampleBuffer* buffer, double durationSeconds, float bpm,
                                 std::vector<EditableWarpMarker>& markers) {
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    canvasSize.y = kCanvasHeight;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawCanvasFrame(drawList, canvasPos, canvasSize);
    drawWaveform(buffer, drawList, canvasPos, canvasSize, IM_COL32(120, 220, 150, 255));

    // Catch-all for click-to-add, drawn first so marker handles (below)
    // claim hover/clicks at their own pixel instead — same idiom as
    // PianoRollView.
    ImGui::SetCursorScreenPos(canvasPos);
    ImGui::InvisibleButton("waveform_canvas", canvasSize);
    const bool addRequested = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    const ImVec2 clickPos = ImGui::GetMousePos();

    int markerToRemove = -1;
    for (std::size_t i = 0; i < markers.size(); ++i) {
        const double fraction = durationSeconds > 0.0 ? markers[i].audioTimeSeconds / durationSeconds : 0.0;
        const float x = canvasPos.x + static_cast<float>(std::clamp(fraction, 0.0, 1.0)) * canvasSize.x;
        drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(255, 210, 60, 255),
                           2.0f);

        ImGui::PushID(static_cast<int>(i));
        ImGui::SetCursorScreenPos(ImVec2(x - 5.0f, canvasPos.y));
        ImGui::InvisibleButton("marker_handle", ImVec2(10.0f, canvasSize.y));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && canvasSize.x > 0.0f &&
            durationSeconds > 0.0) {
            const float mouseX = ImGui::GetMousePos().x;
            const double newTime =
                std::clamp(static_cast<double>((mouseX - canvasPos.x) / canvasSize.x) * durationSeconds, 0.0,
                           durationSeconds);
            markers[i].audioTimeSeconds = newTime;
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && markers.size() > 2) {
            markerToRemove = static_cast<int>(i);
        }
        ImGui::PopID();
    }
    if (markerToRemove >= 0) {
        markers.erase(markers.begin() + markerToRemove);
    }

    if (addRequested && durationSeconds > 0.0) {
        const double t = std::clamp(static_cast<double>((clickPos.x - canvasPos.x) / canvasSize.x) * durationSeconds,
                                     0.0, durationSeconds);
        const double beat = t * static_cast<double>(bpm) / 60.0;
        markers.push_back(EditableWarpMarker{t, beat});
    }

    ImGui::SetCursorScreenPos(ImVec2(canvasPos.x, canvasPos.y + canvasSize.y));
}

void WaveformView::drawReadOnly(const AudioSampleBuffer* buffer, double durationSeconds, double playheadSeconds,
                                 bool isPlaying) {
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    canvasSize.y = kCanvasHeight;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawCanvasFrame(drawList, canvasPos, canvasSize);
    drawWaveform(buffer, drawList, canvasPos, canvasSize, IM_COL32(90, 200, 255, 255));

    if (isPlaying && durationSeconds > 0.0) {
        const double fraction = std::clamp(playheadSeconds / durationSeconds, 0.0, 1.0);
        const float x = canvasPos.x + static_cast<float>(fraction) * canvasSize.x;
        drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(255, 90, 90, 255),
                           2.0f);
    }

    ImGui::Dummy(canvasSize);
}

}  // namespace daw::gui::waveform_editor
