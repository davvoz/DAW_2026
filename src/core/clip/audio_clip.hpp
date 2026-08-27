#pragma once

#include <memory>

#include "core/clip/audio_sample_buffer.hpp"
#include "core/looping/loop_region.hpp"
#include "core/warping/warp_marker_track.hpp"

namespace daw::core::clip {

// An audio region placed on the project timeline. Owns (shares) its native
// source audio, a start position, and its own warp/loop settings — this is
// the domain data a future Timeline/Track container (Fase 8+ extension, not
// yet built) will hold one of per placed region.
//
// `warpMarkers` maps this clip's own native audio-time <-> beat (Fase 4);
// it is independent of the project TempoMap (Fase 7) by design, the same
// way Ableton's per-clip warp markers are edited without touching the
// project tempo track. Turning `warpEnabled` on is what makes the clip's
// beats track the *project's* beats during rendering (see
// dsp/clip/clip_renderer.hpp) rather than simply playing at its native
// rate.
//
// `loopRegion.mode` is the sole discriminant for the unit of
// `loopRegion.startPosition`/`endPosition`: `BeatSync` means clip-local
// beats (needing a TempoMap to resolve into audio, only meaningful when
// `warpEnabled`), `FreeSync` means clip-local seconds directly into the
// source audio — the caller is responsible for setting `mode` consistently
// with `warpEnabled` (not enforced here, same "trust domain data, validate
// at the boundary" convention as WarpMarkerTrack/TempoMap), but the two
// fields are independent: a warped clip can still use a `FreeSync` loop.
struct AudioClip {
    std::shared_ptr<const AudioSampleBuffer> source;
    double startPositionSeconds{0.0};

    bool warpEnabled{false};
    daw::core::warping::WarpMarkerTrack warpMarkers;

    bool loopEnabled{false};
    daw::core::looping::LoopRegion loopRegion{};
};

}  // namespace daw::core::clip
