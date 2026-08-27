#pragma once

#include <memory>

#include "core/clip/audio_clip.hpp"
#include "core/clip/audio_sample_buffer.hpp"
#include "core/tempo/tempo_map.hpp"
#include "dsp/timestretch/i_time_stretch_algorithm.hpp"

namespace daw::dsp::clip {

// Produces a buffer ready for direct, linear playback by ClipPlayerNode
// (core/graph/nodes/clip_player_node.hpp): every sample already corresponds
// to a fixed instant of project time, so the audio thread never needs to
// touch a WarpMarkerTrack, a TempoMap, or ITimeStretchAlgorithm.
//
// - `clip.sourceOffsetSeconds`/`sourceLengthSeconds` (checked first, always
//   applied): select the sub-region of `clip.source` actually played.
//   Clip-local audio-time 0 — what warpMarkers/loopRegion below and
//   fadeInSeconds/fadeOutSeconds above are all expressed against — is
//   always this trim's own start, never `clip.source`'s. An untrimmed clip
//   (the default: offset 0.0, length unset) costs nothing extra.
// - If `clip.warpEnabled` is false: returns `clip.source` unchanged when
//   untrimmed (no allocation, no copy) or the trimmed slice otherwise.
// - If `clip.warpEnabled` is true: time-stretches the (possibly trimmed)
//   source through
//   `stretchAlgorithm` so the clip's own beats (per `clip.warpMarkers`)
//   land on the project's beats (per `tempoMap`), using the algorithm's
//   seek()/process()/finish() streaming lifecycle (see
//   i_time_stretch_algorithm.hpp) planned by planWarpRender()
//   (warp_render_plan.hpp): the exact input/output span for every chunk is
//   computed from the clip's real, possibly non-uniform warp mapping — a
//   warp marker's effect is honored to the exact output frame, not
//   approximated at any fixed chunk granularity, and the stream is never
//   reset mid-render (no per-chunk discontinuity). Not realtime-safe —
//   allocates, and calls ITimeStretchAlgorithm methods, which the
//   interface itself documents as unsuitable for the audio thread (see
//   i_time_stretch_algorithm.hpp). `tempoMap` must not be null in this
//   case; if it is, this falls back to returning `clip.source` unwarped
//   rather than dereferencing null — a documented degenerate fallback, not
//   a silent correctness guarantee.
// - If `clip.loopEnabled` is true (checked after the above): slices the
//   content down to `clip.loopRegion` and bakes a single equal-power
//   crossfade at the seam (applyEqualPowerCrossfade, Fase 6) — once,
//   offline, exactly matching that function's own documented "apply once
//   to an in-memory buffer, never per-block" contract. Never shortens the
//   loop to fit a crossfade: if the full crossfade length isn't available,
//   plays a hard cut at the seam instead (see clip_renderer.cpp).
// - If `clip.fadeInSeconds`/`fadeOutSeconds` are set (checked last, after
//   warp and loop): bakes a linear amplitude fade envelope into the final
//   buffer. A no-op (no allocation) when both are 0.0, the default.
//
// This function's design went through five Design Review rounds (see
// ARCHITECTURE.md Fase 9) before landing on the seek()/process()/finish()
// approach above; every earlier, rejected design (one call per
// warp-marker segment, a hand-rolled continuous stream, fixed-size
// exact()-per-chunk rendering) is documented there, not here — this
// comment describes only the current, shipped behavior.
[[nodiscard]] std::shared_ptr<const daw::core::clip::AudioSampleBuffer> prepareClipBuffer(
    const daw::core::clip::AudioClip& clip, daw::dsp::timestretch::ITimeStretchAlgorithm& stretchAlgorithm,
    const daw::core::tempo::TempoMap* tempoMap);

}  // namespace daw::dsp::clip
