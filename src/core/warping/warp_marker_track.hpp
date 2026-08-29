#pragma once

#include <cstddef>
#include <vector>

#include "core/warping/warp_marker.hpp"
#include "core/warping/warp_mode.hpp"

namespace daw::core::warping {

class WarpMarkerTrack {
public:

    WarpMarkerTrack();

    std::size_t insertMarker(WarpMarker marker);

    void removeMarker(std::size_t index);

    void moveMarker(std::size_t index, WarpMarker newPosition);

    void setMarkers(std::vector<WarpMarker> markers);

    [[nodiscard]] std::size_t numMarkers() const noexcept { return markers_.size(); }
    [[nodiscard]] const WarpMarker& marker(std::size_t index) const { return markers_[index]; }

    [[nodiscard]] double audioTimeToBeat(double audioTimeSeconds) const;
    [[nodiscard]] double beatToAudioTime(double beatPosition) const;

    [[nodiscard]] static double snapToGrid(double beatPosition, double gridResolutionBeats);

    WarpMode stretchMode{WarpMode::Complex};

private:
    void sortMarkers();

    std::vector<WarpMarker> markers_;
};

}
