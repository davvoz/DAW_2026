#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace daw::gui::arrangement {

// A clip identified by its position in ArrangementTrack::clips or ::midiClips. Which of the
// two depends on the owning track's kind, which callers resolve separately -- this type just
// names a slot, the same way the original code's plain (trackIndex, clipIndex) pair did.
struct ClipSelection {
    std::size_t trackIndex{0};
    std::size_t clipIndex{0};

    [[nodiscard]] bool operator==(const ClipSelection&) const noexcept = default;
};

// An axis-aligned screen-space rectangle, kept free of any GUI-toolkit type so hit-testing
// stays plain arithmetic and is testable without a display.
struct ScreenRect {
    float minX{0.0f};
    float minY{0.0f};
    float maxX{0.0f};
    float maxY{0.0f};
};

[[nodiscard]] bool rectsOverlap(const ScreenRect& a, const ScreenRect& b);

// Owns every piece of selection state the arrangement view juggles: the single "current" clip
// (drives the clip editor panel), the multi-clip selection (drag/copy/duplicate), the
// multi-track selection (header checkboxes), and marquee-drag bookkeeping. Pure state machine,
// no GUI-toolkit dependency -- the view feeds it plain coordinates and booleans.
class SelectionModel {
public:
    // Click on a clip: `additive` (ctrl held) toggles membership in the multi-selection, a
    // plain click replaces it outright. Either way the clicked clip becomes current and any
    // track selection is cleared.
    void clickClip(ClipSelection clip, bool additive);

    void toggleTrack(std::size_t trackIndex);

    void clearAll();
    void clearClipSelection();
    void clearTrackSelection();

    void addSelectedTrack(std::size_t trackIndex);
    void addSelectedClip(ClipSelection clip);
    // Sets the multi-selection wholesale and makes its last entry current (paste/duplicate).
    void replaceSelectedClips(std::vector<ClipSelection> clips);
    // Makes the last entry of the current multi-selection current, if there is one (paste).
    void syncCurrentToLastSelectedClip();

    void setCurrent(std::optional<ClipSelection> clip);

    // Call after the clip at (trackIndex, clipIndex) has been erased: drops `current` if it
    // pointed into that track, drops the removed entry from the multi-selection, and shifts
    // every remaining entry in that same track down by one past the removed index.
    void notifyClipRemoved(std::size_t trackIndex, std::size_t clipIndex);
    // Same, for a whole track having been erased.
    void notifyTrackRemoved(std::size_t trackIndex);

    void beginMarquee(float anchorX, float anchorY, bool additive);
    [[nodiscard]] bool isMarqueeActive() const noexcept { return marquee_.has_value(); }
    [[nodiscard]] ScreenRect marqueeRect(float currentX, float currentY) const;
    // `candidates` is every selectable clip's current screen rect; the multi-selection becomes
    // the marquee's base selection (empty unless additive) plus every candidate it overlaps.
    void updateMarquee(float currentX, float currentY,
                        const std::vector<std::pair<ClipSelection, ScreenRect>>& candidates);
    void endMarquee();

    [[nodiscard]] bool isClipSelected(ClipSelection clip) const;
    [[nodiscard]] bool isTrackSelected(std::size_t trackIndex) const;

    [[nodiscard]] const std::optional<ClipSelection>& current() const noexcept { return current_; }
    [[nodiscard]] const std::vector<ClipSelection>& selectedClips() const noexcept { return selectedClips_; }
    [[nodiscard]] const std::vector<std::size_t>& selectedTracks() const noexcept { return selectedTracks_; }

private:
    std::optional<ClipSelection> current_;
    std::vector<ClipSelection> selectedClips_;
    std::vector<std::size_t> selectedTracks_;

    struct MarqueeState {
        float anchorX{0.0f};
        float anchorY{0.0f};
        bool additive{false};
        std::vector<ClipSelection> baseSelection;
    };
    std::optional<MarqueeState> marquee_;
};

}
