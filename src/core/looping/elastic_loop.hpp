#pragma once

#include "core/warping/warp_marker_track.hpp"

namespace daw::core::looping {

[[nodiscard]] double computeElasticLoopStretchRatio(const daw::core::warping::WarpMarkerTrack& track,
                                                     double startBeat, double endBeat,
                                                     double targetDurationSeconds);

}
