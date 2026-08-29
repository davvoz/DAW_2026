#pragma once

#include <memory>
#include <optional>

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

    // Selects a sub-region of `source` to actually play, in source's own
    // native seconds (source frame 0 == 0.0, unaffected by any trim already
    // applied) — the everyday edit of dragging a region's edges in any DAW.
    // sourceOffsetSeconds is where playback starts within source;
    // sourceLengthSeconds is how much of it to use (nullopt, the default,
    // means "to source's own end" — an untrimmed clip). Clip-local time 0 —
    // what warpMarkers/loopRegion below are expressed against — is always
    // this trim's own start, never source's, so trimming never requires
    // re-editing existing warp markers or loop points.
    double sourceOffsetSeconds{0.0};
    std::optional<double> sourceLengthSeconds{};

    bool warpEnabled{false};
    daw::core::warping::WarpMarkerTrack warpMarkers;

    // Transpose, in semitones, applied by the same time-stretch engine that
    // renders warpMarkers (see dsp/clip/clip_renderer.hpp's renderWarped());
    // only takes effect while warpEnabled is true, matching Ableton's own
    // Clip View, where Transpose is a control of the Warp engine rather than
    // an operation available on an unwarped clip. 0.0 (the default) is a
    // no-op.
    double pitchSemitones{0.0};

    bool loopEnabled{false};
    daw::core::looping::LoopRegion loopRegion{};

    // Linear amplitude fade applied to the final rendered buffer (after
    // warp and loop baking, see dsp/clip/clip_renderer.hpp), in seconds of
    // project time. 0.0 (the default) means no fade — a no-op that costs
    // nothing extra in prepareClipBuffer(). Baked offline like every other
    // clip property so far, not a live graph parameter: ClipPlayerNode
    // stays a simple linear read (see decisione 2 di Fase 9).
    double fadeInSeconds{0.0};
    double fadeOutSeconds{0.0};
};

}  // namespace daw::core::clip
