#pragma once

namespace daw::core::warping {

// One point in the audio-time <-> song-time mapping. `audioTimeSeconds` is
// a position in the original, unwarped audio; `beatPosition` is where that
// same instant lands on the song timeline, in beats.
struct WarpMarker {
    double audioTimeSeconds{0.0};
    double beatPosition{0.0};
};

}  // namespace daw::core::warping
