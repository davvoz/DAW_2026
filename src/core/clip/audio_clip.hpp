#pragma once

#include <memory>
#include <optional>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/looping/loop_region.hpp"
#include "core/warping/warp_marker_track.hpp"

namespace daw::core::clip {

struct AudioClip {
    std::shared_ptr<const AudioSampleBuffer> source;
    double startPositionSeconds{0.0};

    double sourceOffsetSeconds{0.0};
    std::optional<double> sourceLengthSeconds{};

    bool warpEnabled{false};
    daw::core::warping::WarpMarkerTrack warpMarkers;

    double pitchSemitones{0.0};

    bool loopEnabled{false};
    daw::core::looping::LoopRegion loopRegion{};

    double fadeInSeconds{0.0};
    double fadeOutSeconds{0.0};
};

}
