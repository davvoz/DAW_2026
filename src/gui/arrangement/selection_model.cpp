#include "gui/arrangement/selection_model.hpp"

#include <algorithm>

namespace daw::gui::arrangement {

bool rectsOverlap(const ScreenRect& a, const ScreenRect& b) {
    return a.minX <= b.maxX && a.maxX >= b.minX && a.minY <= b.maxY && a.maxY >= b.minY;
}

void SelectionModel::clickClip(ClipSelection clip, bool additive) {
    if (additive) {
        const auto it = std::find(selectedClips_.begin(), selectedClips_.end(), clip);
        if (it != selectedClips_.end()) {
            selectedClips_.erase(it);
        } else {
            selectedClips_.push_back(clip);
        }
    } else {
        selectedClips_ = {clip};
    }
    selectedTracks_.clear();
    current_ = clip;
}

void SelectionModel::toggleTrack(std::size_t trackIndex) {
    const auto it = std::find(selectedTracks_.begin(), selectedTracks_.end(), trackIndex);
    if (it != selectedTracks_.end()) {
        selectedTracks_.erase(it);
    } else {
        selectedTracks_.push_back(trackIndex);
    }
}

void SelectionModel::clearAll() {
    current_.reset();
    selectedClips_.clear();
    selectedTracks_.clear();
    marquee_.reset();
}

void SelectionModel::clearClipSelection() { selectedClips_.clear(); }
void SelectionModel::clearTrackSelection() { selectedTracks_.clear(); }

void SelectionModel::addSelectedTrack(std::size_t trackIndex) { selectedTracks_.push_back(trackIndex); }
void SelectionModel::addSelectedClip(ClipSelection clip) { selectedClips_.push_back(clip); }

void SelectionModel::replaceSelectedClips(std::vector<ClipSelection> clips) {
    selectedClips_ = std::move(clips);
    current_ = selectedClips_.empty() ? std::optional<ClipSelection>{} : selectedClips_.back();
}

void SelectionModel::syncCurrentToLastSelectedClip() {
    if (!selectedClips_.empty()) {
        current_ = selectedClips_.back();
    }
}

void SelectionModel::setCurrent(std::optional<ClipSelection> clip) { current_ = clip; }

void SelectionModel::notifyClipRemoved(std::size_t trackIndex, std::size_t clipIndex) {
    if (current_.has_value() && current_->trackIndex == trackIndex) {
        current_.reset();
    }
    selectedClips_.erase(std::remove_if(selectedClips_.begin(), selectedClips_.end(),
                                         [&](const ClipSelection& s) {
                                             return s.trackIndex == trackIndex && s.clipIndex == clipIndex;
                                         }),
                          selectedClips_.end());
    for (auto& s : selectedClips_) {
        if (s.trackIndex == trackIndex && s.clipIndex > clipIndex) {
            --s.clipIndex;
        }
    }
}

void SelectionModel::notifyTrackRemoved(std::size_t trackIndex) {
    if (current_.has_value() && current_->trackIndex == trackIndex) {
        current_.reset();
    }
    selectedClips_.erase(
        std::remove_if(selectedClips_.begin(), selectedClips_.end(),
                        [&](const ClipSelection& s) { return s.trackIndex == trackIndex; }),
        selectedClips_.end());
    for (auto& s : selectedClips_) {
        if (s.trackIndex > trackIndex) {
            --s.trackIndex;
        }
    }
    selectedTracks_.erase(std::remove(selectedTracks_.begin(), selectedTracks_.end(), trackIndex),
                           selectedTracks_.end());
    for (auto& idx : selectedTracks_) {
        if (idx > trackIndex) {
            --idx;
        }
    }
}

void SelectionModel::beginMarquee(float anchorX, float anchorY, bool additive) {
    MarqueeState state;
    state.anchorX = anchorX;
    state.anchorY = anchorY;
    state.additive = additive;
    state.baseSelection = additive ? selectedClips_ : std::vector<ClipSelection>{};
    if (!additive) {
        current_.reset();
        selectedClips_.clear();
        selectedTracks_.clear();
    }
    marquee_ = std::move(state);
}

ScreenRect SelectionModel::marqueeRect(float currentX, float currentY) const {
    if (!marquee_.has_value()) {
        return ScreenRect{};
    }
    return ScreenRect{std::min(marquee_->anchorX, currentX), std::min(marquee_->anchorY, currentY),
                       std::max(marquee_->anchorX, currentX), std::max(marquee_->anchorY, currentY)};
}

void SelectionModel::updateMarquee(float currentX, float currentY,
                                    const std::vector<std::pair<ClipSelection, ScreenRect>>& candidates) {
    if (!marquee_.has_value()) {
        return;
    }
    const ScreenRect rect = marqueeRect(currentX, currentY);
    selectedClips_ = marquee_->baseSelection;
    for (const auto& [clip, candidateRect] : candidates) {
        if (!rectsOverlap(rect, candidateRect)) {
            continue;
        }
        if (std::find(selectedClips_.begin(), selectedClips_.end(), clip) == selectedClips_.end()) {
            selectedClips_.push_back(clip);
        }
    }
    current_ = selectedClips_.empty() ? std::optional<ClipSelection>{} : selectedClips_.back();
}

void SelectionModel::endMarquee() { marquee_.reset(); }

bool SelectionModel::isClipSelected(ClipSelection clip) const {
    return std::find(selectedClips_.begin(), selectedClips_.end(), clip) != selectedClips_.end();
}

bool SelectionModel::isTrackSelected(std::size_t trackIndex) const {
    return std::find(selectedTracks_.begin(), selectedTracks_.end(), trackIndex) != selectedTracks_.end();
}

}
