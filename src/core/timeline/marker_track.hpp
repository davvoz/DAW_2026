#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace daw::core::timeline {

struct MusicalMarker {
    double beatPosition{0.0};
    std::string name;
};

class MarkerTrack {
public:

    std::size_t insertMarker(MusicalMarker marker);

    void removeMarker(std::size_t index);

    void moveMarker(std::size_t index, double newBeatPosition);

    [[nodiscard]] std::size_t numMarkers() const noexcept { return markers_.size(); }
    [[nodiscard]] const MusicalMarker& marker(std::size_t index) const { return markers_[index]; }

private:
    void sortMarkers();

    std::vector<MusicalMarker> markers_;
};

}
