#include "gui/waveform_editor/waveform_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include <imgui.h>

namespace daw::gui::waveform_editor {

using daw::core::clip::AudioSampleBuffer;

namespace {
constexpr float kCanvasHeight = 150.0f;

// Minimum audio-time separation enforced between any two warp markers'
// (fixed) audioTimeSeconds when a new marker is added. Two markers anchored
// too close together in the source recording imply an extreme local slope
// in the beat<->audio-time mapping (see warpBeatToAudioTime()), which
// clip_renderer.cpp's renderWarped() can translate into an enormous implied
// render duration for a normal, short clip (measured during the Fase 9
// Design Review: a couple of adjacent markers implying gigabytes of
// output). Since audioTimeSeconds no longer changes once a marker exists
// (see EditableWarpMarker's own doc comment), this check at add-time is
// sufficient on its own — no drag can ever bring two markers' audio-time
// anchors closer together after that. 20ms is well below what's
// perceptible while editing but bounds the worst-case slope to something
// sane. See clip_renderer.cpp's kMaxRenderSeconds for a second line of
// defense.
constexpr double kMinMarkerSeparationSeconds = 0.02;

// Minimum beat separation enforced between a dragged marker and its
// immediate neighbors (by audioTimeSeconds order, see allowedBeatRange()).
// Purely to keep the two orderings (audio-time, beat) strictly in lockstep
// — the invariant warpAudioTimeToBeat()/warpBeatToAudioTime() require — and
// to avoid a zero-width segment; unlike kMinMarkerSeparationSeconds above,
// this is not itself a crash-safety bound (that risk lives entirely on the
// audio-time axis, fixed at add-time).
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

// The [lower, upper] beat range `markers[excludeIndex]` may move within
// without coming closer than kMinMarkerSeparationBeats to a neighboring
// marker's own beatPosition — "neighboring" found by audioTimeSeconds order
// (the fixed identity axis, see EditableWarpMarker's own doc comment), not
// by adjacent vector index: `markers` is deliberately not kept sorted
// during a drag (index i must keep referring to the same logical marker for
// the whole gesture, since ImGui tracks the active widget by ID/index).
// May return lower > upper in a degenerate case (existing markers already
// packed tighter than the minimum); callers must check for that before
// clamping into the range.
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
}  // namespace

bool WaveformView::drawEditable(const AudioSampleBuffer* buffer, double sourceDurationSeconds, double bpm,
                                 std::vector<EditableWarpMarker>& markers) {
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

    // warpAudioTimeToBeat()/warpBeatToAudioTime() require their input
    // sorted by audioTimeSeconds (segment search walks the array by
    // index) — but `markers` itself is deliberately kept in insertion
    // order, never re-sorted, so an in-progress drag's ImGui index stays
    // attached to the same logical marker for the whole gesture. A sorted
    // *copy*, built fresh each frame, is what every beat<->audio-time
    // computation below reads instead; `markers` itself is only ever
    // indexed directly for drawing/dragging/removing a specific entry.
    std::vector<EditableWarpMarker> sortedMarkers = markers;
    std::sort(sortedMarkers.begin(), sortedMarkers.end(),
              [](const EditableWarpMarker& a, const EditableWarpMarker& b) {
                  return a.audioTimeSeconds < b.audioTimeSeconds;
              });

    // The x-axis is beat time, not raw audio time (see this file's own doc
    // comment on drawEditable) — a fixed ruler anchored to the project's
    // tempo (see computeWarpEditorBeatRange()'s own doc comment for why it
    // must not be derived from `markers`), so the ruler itself never moves
    // as a side effect of the very edit being made.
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

    // Catch-all for click-to-add, submitted first and covering the whole
    // canvas. Without SetNextItemAllowOverlap(), this permanently claims
    // ImGui's hover for the frame at every pixel inside it (ItemHoverable's
    // "first hoverable widget at this position wins" rule), so every marker
    // handle drawn on top of it (below) would never register as
    // hovered/active at all — dragging a marker would silently register as
    // a click on the canvas underneath instead, creating a brand new marker
    // rather than moving the one under the cursor. Same fix already applied
    // to the timeline's own lane/clip overlap, see drawTimeline()'s own
    // comment on this exact rule.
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
        // The new marker anchors whatever audio-time the *current* mapping
        // already assigns to this beat — a deliberate no-op insertion (the
        // mapping is unchanged until the user drags it away from here),
        // matching real DAW behavior for "add a marker without touching
        // anything yet".
        const double audioTime = std::clamp(warpBeatToAudioTime(sortedMarkers, beat), 0.0, sourceDurationSeconds);
        if (!tooCloseToAnExistingMarker(markers, audioTime)) {
            markers.push_back(EditableWarpMarker{audioTime, beat});
            changed = true;
        }
    }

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

}  // namespace daw::gui::waveform_editor
