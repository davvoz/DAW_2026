#include "gui/waveform_editor/waveform_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>

#include <imgui.h>

namespace daw::gui::waveform_editor {

using daw::core::clip::AudioSampleBuffer;

namespace {
constexpr float kCanvasHeight = 150.0f;

constexpr double kMinMarkerSeparationSeconds = 0.02;

constexpr double kMinMarkerSeparationBeats = 1e-4;

void drawCanvasFrame(ImDrawList* drawList, ImVec2 canvasPos, ImVec2 canvasSize) {
    drawList->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                             IM_COL32(20, 20, 24, 255));
    drawList->AddRect(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                       IM_COL32(80, 80, 90, 255));
}

void drawColumns(const std::vector<WaveformColumn>& columns, ImDrawList* drawList, ImVec2 canvasPos,
                  ImVec2 canvasSize, ImU32 color) {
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

void drawWaveform(const AudioSampleBuffer* buffer, ImDrawList* drawList, ImVec2 canvasPos, ImVec2 canvasSize,
                   ImU32 color) {
    if (buffer == nullptr || buffer->numFrames() == 0) {
        return;
    }
    const auto pixelWidth = static_cast<int>(canvasSize.x);
    drawColumns(computeWaveformColumns(buffer->channels[0], pixelWidth), drawList, canvasPos, canvasSize, color);
}

std::pair<double, double> allowedBeatRange(const std::vector<EditableWarpMarker>& markers, std::size_t excludeIndex) {
    double lower = -1e18;
    double upper = 1e18;
    const double ownAudioTime = markers[excludeIndex].audioTimeSeconds;
    for (std::size_t i = 0; i < markers.size(); ++i) {
        if (i == excludeIndex) {
            continue;
        }
        if (markers[i].audioTimeSeconds <= ownAudioTime) {
            lower = std::max(lower, markers[i].beatPosition + kMinMarkerSeparationBeats);
        } else {
            upper = std::min(upper, markers[i].beatPosition - kMinMarkerSeparationBeats);
        }
    }
    return {lower, upper};
}

bool tooCloseToAnExistingMarker(const std::vector<EditableWarpMarker>& markers, double audioTimeSeconds) {
    return std::any_of(markers.begin(), markers.end(), [&](const EditableWarpMarker& m) {
        return std::fabs(m.audioTimeSeconds - audioTimeSeconds) < kMinMarkerSeparationSeconds;
    });
}

void drawBarBeatGrid(const daw::core::tempo::TimeSignatureMap& timeSignatureMap, double clipStartPositionBeats,
                      double minBeat, double totalBeats, ImDrawList* drawList, ImVec2 canvasPos, ImVec2 canvasSize) {
    if (totalBeats <= 0.0) {
        return;
    }
    const double maxBeat = minBeat + totalBeats;
    const auto firstBeatIndex = static_cast<std::int64_t>(std::floor(minBeat));
    const auto lastBeatIndex = static_cast<std::int64_t>(std::ceil(maxBeat));
    const double pixelsPerBeat = canvasSize.x / totalBeats;

    for (std::int64_t beatIndex = firstBeatIndex; beatIndex <= lastBeatIndex; ++beatIndex) {
        const double localBeat = static_cast<double>(beatIndex);
        if (localBeat < minBeat || localBeat > maxBeat) {
            continue;
        }
        const double globalBeat = std::max(clipStartPositionBeats + localBeat, 0.0);
        const auto musicalPos = timeSignatureMap.beatToMusicalPosition(globalBeat);
        const bool isBarStart = musicalPos.beatInBar == 0;
        if (!isBarStart && pixelsPerBeat <= 10.0f) {
            continue;
        }

        const float fraction = static_cast<float>((localBeat - minBeat) / totalBeats);
        const float x = canvasPos.x + fraction * canvasSize.x;
        drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y),
                           isBarStart ? IM_COL32(160, 160, 175, 210) : IM_COL32(75, 75, 85, 140), isBarStart ? 1.5f : 1.0f);
        if (isBarStart) {
            char label[16];
            std::snprintf(label, sizeof(label), "%lld", static_cast<long long>(musicalPos.bar + 1));
            drawList->AddText(ImVec2(x + 3.0f, canvasPos.y + 2.0f), IM_COL32(195, 195, 205, 230), label);
        }
    }
}

void drawEditorPlayhead(double minBeat, double totalBeats, double clipStartPositionBeats,
                         std::optional<double> playheadSongBeats, ImDrawList* drawList, ImVec2 canvasPos,
                         ImVec2 canvasSize) {
    if (!playheadSongBeats.has_value() || totalBeats <= 0.0) {
        return;
    }
    const double localBeat = *playheadSongBeats - clipStartPositionBeats;
    if (localBeat < minBeat || localBeat > minBeat + totalBeats) {
        return;
    }
    const float fraction = static_cast<float>((localBeat - minBeat) / totalBeats);
    const float x = canvasPos.x + fraction * canvasSize.x;
    drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(220, 60, 60, 255), 2.0f);
}
}

bool WaveformView::drawEditable(const AudioSampleBuffer* buffer, double sourceDurationSeconds, double bpm,
                                 std::vector<EditableWarpMarker>& markers,
                                 const daw::core::tempo::TimeSignatureMap& timeSignatureMap,
                                 double clipStartPositionBeats, std::optional<double> playheadSongBeats) {
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    canvasSize.y = kCanvasHeight;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawCanvasFrame(drawList, canvasPos, canvasSize);

    if (buffer == nullptr || buffer->numFrames() == 0 || markers.size() < 2 || sourceDurationSeconds <= 0.0 ||
        canvasSize.x <= 0.0f) {
        ImGui::Dummy(canvasSize);
        return false;
    }

    std::vector<EditableWarpMarker> sortedMarkers = markers;
    std::sort(sortedMarkers.begin(), sortedMarkers.end(),
              [](const EditableWarpMarker& a, const EditableWarpMarker& b) {
                  return a.audioTimeSeconds < b.audioTimeSeconds;
              });

    const auto [minBeat, totalBeats] = computeWarpEditorBeatRange(sourceDurationSeconds, bpm);
    const double maxBeat = minBeat + totalBeats;
    if (totalBeats <= 0.0) {
        ImGui::Dummy(canvasSize);
        return false;
    }

    bool changed = false;

    const auto pixelWidth = static_cast<int>(canvasSize.x);
    drawColumns(computeWarpedWaveformColumns(*buffer, sortedMarkers, minBeat, totalBeats, pixelWidth), drawList,
                canvasPos, canvasSize, IM_COL32(120, 220, 150, 255));

    drawBarBeatGrid(timeSignatureMap, clipStartPositionBeats, minBeat, totalBeats, drawList, canvasPos, canvasSize);

    ImGui::SetCursorScreenPos(canvasPos);
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("waveform_canvas", canvasSize);
    const bool addRequested = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    const ImVec2 clickPos = ImGui::GetMousePos();

    int markerToRemove = -1;
    for (std::size_t i = 0; i < markers.size(); ++i) {
        const double fraction = (markers[i].beatPosition - minBeat) / totalBeats;
        const float x = canvasPos.x + static_cast<float>(std::clamp(fraction, 0.0, 1.0)) * canvasSize.x;
        drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(255, 210, 60, 255),
                           2.0f);

        ImGui::PushID(static_cast<int>(i));
        ImGui::SetCursorScreenPos(ImVec2(x - 5.0f, canvasPos.y));
        ImGui::InvisibleButton("marker_handle", ImVec2(10.0f, canvasSize.y));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && canvasSize.x > 0.0f) {
            const float mouseX = ImGui::GetMousePos().x;
            const double newBeat =
                minBeat + static_cast<double>((mouseX - canvasPos.x) / canvasSize.x) * totalBeats;
            const auto [lower, upper] = allowedBeatRange(markers, i);
            if (lower <= upper) {
                markers[i].beatPosition = std::clamp(newBeat, lower, upper);
                changed = true;
            }
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && markers.size() > 2) {
            markerToRemove = static_cast<int>(i);
        }
        ImGui::PopID();
    }
    if (markerToRemove >= 0) {
        markers.erase(markers.begin() + markerToRemove);
        changed = true;
    }

    if (addRequested) {
        const double clickFraction = static_cast<double>((clickPos.x - canvasPos.x) / canvasSize.x);
        const double beat = std::clamp(minBeat + clickFraction * totalBeats, minBeat, maxBeat);

        const double audioTime = std::clamp(warpBeatToAudioTime(sortedMarkers, beat), 0.0, sourceDurationSeconds);
        if (!tooCloseToAnExistingMarker(markers, audioTime)) {
            markers.push_back(EditableWarpMarker{audioTime, beat});
            changed = true;
        }
    }

    drawEditorPlayhead(minBeat, totalBeats, clipStartPositionBeats, playheadSongBeats, drawList, canvasPos, canvasSize);

    ImGui::SetCursorScreenPos(ImVec2(canvasPos.x, canvasPos.y + canvasSize.y));
    return changed;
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

}
