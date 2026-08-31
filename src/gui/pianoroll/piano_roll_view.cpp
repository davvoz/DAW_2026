#include "gui/pianoroll/piano_roll_view.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <imgui.h>

namespace daw::gui::pianoroll {

using daw::core::midi::MidiClip;
using daw::core::midi::MidiNoteEvent;

namespace {
constexpr std::uint8_t kDefaultVelocity = 100;
constexpr float kResizeHandleWidthPx = 8.0f;

bool isBlackKey(std::uint8_t pitch) noexcept {
    constexpr bool kBlack[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    return kBlack[pitch % 12];
}

// Mirrors MidiClipPlayerNode::process()'s own loop-wrap math (core/graph/nodes/midi_clip_player_node.cpp)
// so the cursor shown here lands on the same clip-local beat the audio engine is actually
// scheduling notes against, including the wraparound while a looping clip repeats.
void drawPlayhead(const MidiClip& clip, std::optional<double> playheadSongBeats,
                   const PianoRollGridSettings& settings, ImDrawList* drawList, ImVec2 canvasPos,
                   ImVec2 canvasSize) {
    if (!playheadSongBeats.has_value() || settings.visibleBeats <= 0.0) {
        return;
    }
    double localBeat = *playheadSongBeats - clip.startPositionBeats;
    if (clip.loopEnabled && clip.loopRegion.isValid() && clip.loopRegion.length() > 0.0 && localBeat > 0.0) {
        const double loopLengthBeats = clip.loopRegion.length();
        localBeat -= std::floor(localBeat / loopLengthBeats) * loopLengthBeats;
    }
    if (localBeat < 0.0 || localBeat > settings.visibleBeats) {
        return;
    }
    const float x = beatToX(localBeat, canvasPos.x, canvasSize.x, settings);
    drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(220, 60, 60, 255), 2.0f);
}
}

PianoRollView::PianoRollView(PianoRollGridSettings settings) : settings_(settings) {}

void PianoRollView::draw(MidiClip& clip, const daw::core::tempo::TimeSignatureMap& timeSignatureMap,
                          std::optional<double> playheadSongBeats) {

    if (selectedIndex_.has_value() && *selectedIndex_ >= clip.notes.size()) {
        selectedIndex_.reset();
    }

    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    canvasSize.y = std::max(canvasSize.y, 40.0f);
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const int numRows = static_cast<int>(settings_.highestPitch) - static_cast<int>(settings_.lowestPitch) + 1;
    const float rowHeight = numRows > 0 ? canvasSize.y / static_cast<float>(numRows) : canvasSize.y;

    drawList->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                             IM_COL32(24, 24, 28, 255));
    for (int pitch = settings_.lowestPitch; pitch <= settings_.highestPitch; ++pitch) {
        if (!isBlackKey(static_cast<std::uint8_t>(pitch))) {
            continue;
        }
        const float y = pitchToY(static_cast<std::uint8_t>(pitch), canvasPos.y, canvasSize.y, settings_);
        drawList->AddRectFilled(ImVec2(canvasPos.x, y), ImVec2(canvasPos.x + canvasSize.x, y + rowHeight),
                                 IM_COL32(18, 18, 21, 255));
    }

    if (settings_.gridResolutionBeats > 0.0) {
        // Walk bar-by-bar (per the project's actual time signature at each point, which may change
        // and may not even be 4/4) rather than assuming a fixed 4 beats/bar, so grid lines land on
        // real downbeats instead of an arbitrary count.
        constexpr std::int64_t kMaxGridBars = 4000;
        const double clipStartBeats = std::max(clip.startPositionBeats, 0.0);
        const auto startPos = timeSignatureMap.beatToMusicalPosition(clipStartBeats);
        std::int64_t bar = startPos.bar;
        for (std::int64_t i = 0; i < kMaxGridBars; ++i, ++bar) {
            const double barStartGlobalBeat = timeSignatureMap.musicalPositionToBeat({bar, 0, 0});
            const double barLocalBeat = barStartGlobalBeat - clip.startPositionBeats;
            if (barLocalBeat > settings_.visibleBeats + 1e-9) {
                break;
            }

            if (barLocalBeat >= -1e-9) {
                const float x = beatToX(barLocalBeat, canvasPos.x, canvasSize.x, settings_);
                drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(90, 90, 100, 200));
            }

            const double nextBarStartGlobalBeat = timeSignatureMap.musicalPositionToBeat({bar + 1, 0, 0});
            const double beatsInThisBar = nextBarStartGlobalBeat - barStartGlobalBeat;
            for (double b = settings_.gridResolutionBeats; b < beatsInThisBar - 1e-9; b += settings_.gridResolutionBeats) {
                const double localBeat = barLocalBeat + b;
                if (localBeat < -1e-9 || localBeat > settings_.visibleBeats + 1e-9) {
                    continue;
                }
                const float x = beatToX(localBeat, canvasPos.x, canvasSize.x, settings_);
                drawList->AddLine(ImVec2(x, canvasPos.y), ImVec2(x, canvasPos.y + canvasSize.y), IM_COL32(50, 50, 56, 160));
            }
        }
    }
    for (int row = 0; row <= numRows; ++row) {
        const float y = canvasPos.y + static_cast<float>(row) * rowHeight;
        drawList->AddLine(ImVec2(canvasPos.x, y), ImVec2(canvasPos.x + canvasSize.x, y), IM_COL32(50, 50, 56, 120));
    }
    drawList->AddRect(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                       IM_COL32(100, 100, 112, 255));

    ImGui::SetCursorScreenPos(canvasPos);
    ImGui::InvisibleButton("piano_roll_canvas", canvasSize);
    const bool addNoteRequested = ImGui::IsItemClicked(ImGuiMouseButton_Left);
    const ImVec2 clickPos = ImGui::GetMousePos();

    std::vector<std::size_t> notesToDelete;

    for (std::size_t i = 0; i < clip.notes.size(); ++i) {
        MidiNoteEvent& note = clip.notes[i];
        const float x0 = beatToX(note.startBeat, canvasPos.x, canvasSize.x, settings_);
        const float x1 = beatToX(note.startBeat + note.durationBeats, canvasPos.x, canvasSize.x, settings_);
        const float y0 = pitchToY(note.pitch, canvasPos.y, canvasSize.y, settings_);
        const float y1 = y0 + rowHeight;

        drawList->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(80, 180, 255, 230));
        drawList->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(230, 240, 255, 255));

        ImGui::PushID(static_cast<int>(i));

        const float bodyWidth = std::max(x1 - x0 - kResizeHandleWidthPx, 1.0f);
        ImGui::SetCursorScreenPos(ImVec2(x0, y0));
        ImGui::InvisibleButton("note_body", ImVec2(bodyWidth, rowHeight));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 mouse = ImGui::GetMousePos();
            const double snappedBeat =
                snapBeatToGrid(xToBeat(mouse.x, canvasPos.x, canvasSize.x, settings_), settings_.gridResolutionBeats);
            note.startBeat = std::max(snappedBeat, 0.0);
            note.pitch = yToPitch(mouse.y, canvasPos.y, canvasSize.y, settings_);
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
            selectedIndex_ = i;
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            notesToDelete.push_back(i);
        }

        ImGui::SetCursorScreenPos(ImVec2(x1 - kResizeHandleWidthPx, y0));
        ImGui::InvisibleButton("note_resize", ImVec2(kResizeHandleWidthPx, rowHeight));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 mouse = ImGui::GetMousePos();
            const double snappedEndBeat =
                snapBeatToGrid(xToBeat(mouse.x, canvasPos.x, canvasSize.x, settings_), settings_.gridResolutionBeats);
            note.durationBeats = std::max(snappedEndBeat - note.startBeat, settings_.gridResolutionBeats);
        }

        ImGui::PopID();
    }

    if (!notesToDelete.empty()) {

        for (auto it = notesToDelete.rbegin(); it != notesToDelete.rend(); ++it) {
            clip.notes.erase(clip.notes.begin() + static_cast<std::ptrdiff_t>(*it));
        }
        if (selectedIndex_.has_value()) {
            bool selectedWasDeleted = false;
            std::size_t shift = 0;
            for (std::size_t deletedIndex : notesToDelete) {
                if (deletedIndex == *selectedIndex_) {
                    selectedWasDeleted = true;
                    break;
                }
                if (deletedIndex < *selectedIndex_) {
                    ++shift;
                }
            }
            if (selectedWasDeleted) {
                selectedIndex_.reset();
            } else {
                *selectedIndex_ -= shift;
            }
        }
    }

    if (addNoteRequested) {
        MidiNoteEvent note;
        note.pitch = yToPitch(clickPos.y, canvasPos.y, canvasSize.y, settings_);
        note.velocity = kDefaultVelocity;
        note.channel = 0;
        note.startBeat =
            std::max(snapBeatToGrid(xToBeat(clickPos.x, canvasPos.x, canvasSize.x, settings_),
                                     settings_.gridResolutionBeats),
                      0.0);
        note.durationBeats = settings_.gridResolutionBeats;
        clip.notes.push_back(note);
        selectedIndex_ = clip.notes.size() - 1;
    }

    drawPlayhead(clip, playheadSongBeats, settings_, drawList, canvasPos, canvasSize);

    ImGui::SetCursorScreenPos(ImVec2(canvasPos.x, canvasPos.y + canvasSize.y));
}

}
