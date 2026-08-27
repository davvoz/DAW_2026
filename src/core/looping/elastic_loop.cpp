#include "core/looping/elastic_loop.hpp"

namespace daw::core::looping {

double computeElasticLoopStretchRatio(const daw::core::warping::WarpMarkerTrack& track, double startBeat,
                                       double endBeat, double targetDurationSeconds) {
    if (targetDurationSeconds <= 0.0) {
        return 1.0;
    }
    const double naturalDuration = track.beatToAudioTime(endBeat) - track.beatToAudioTime(startBeat);
    if (naturalDuration <= 0.0) {
        return 1.0;
    }
    return targetDurationSeconds / naturalDuration;
}

}  // namespace daw::core::looping
