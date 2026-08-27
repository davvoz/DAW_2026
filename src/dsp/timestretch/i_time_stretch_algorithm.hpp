#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "core/warping/warp_mode.hpp"

namespace daw::dsp::timestretch {

struct TimeStretchParameters {
    double stretchRatio{1.0};          // 1.0 = no stretch
    double pitchShiftSemitones{0.0};   // 0.0 = no shift
};

// Alias, not a new type: WarpMode is Core domain data (a clip's own warp
// mode choice); this interface just reuses it rather than defining a
// second, structurally-identical enum. Moved to core/warping/warp_mode.hpp
// in Fase 9 to fix a Core -> DSP dependency inversion (WarpMarkerTrack
// needed this type) — see ARCHITECTURE.md Fase 9 Design Review, difetto
// C10. Every existing use of TimeStretchMode keeps compiling unchanged.
using TimeStretchMode = daw::core::warping::WarpMode;

// One instance processes one continuous stream. Implementations (Signalsmith
// Stretch by default, RubberBand optionally — Phase 5) are explicitly NOT
// required to be realtime-safe: quality time-stretching needs internal
// analysis buffering that doesn't belong on the audio thread. The audio
// graph is expected to run stretch nodes ahead of playback and feed the
// realtime callback from the resulting buffer, not call process() inline;
// that boundary is finalized when a Clip/Warp graph node lands (Phase 9+).
//
// Streaming lifecycle (added in Fase 9 after three review rounds — see
// ARCHITECTURE.md Fase 9 Design Review for the full history of what didn't
// work): seek() once to start a stream, any number of process() calls to
// continue it, finish() once to drain the tail, then reset() before the
// next stream. This mirrors the usage the underlying reference library
// itself documents (signalsmith-stretch's cmd/main.cpp): a single
// process() call cannot be split into several smaller ones at the naive
// 1:1 input/output ratio implied by the caller's own time-map, because the
// algorithm's output for a given output position depends on input up to
// `inputLatency() + outputLatency()` frames *ahead* of the naive mapped
// position — a caller stepping through a non-uniform time-map (e.g. a
// warped clip) must compute that lookahead itself via inputLatency()/
// outputLatency() and supply the correspondingly larger input span; the
// algorithm cannot infer it, since only the caller knows the time-map.
class ITimeStretchAlgorithm {
public:
    virtual ~ITimeStretchAlgorithm() = default;

    virtual void prepare(double sampleRate, std::uint32_t numChannels, TimeStretchMode mode) = 0;
    virtual void setParameters(const TimeStretchParameters& parameters) = 0;

    // Frames of internal lookahead, valid after prepare(). To produce
    // output up to (absolute, from-stream-start) output frame `o`, a
    // caller following a time-map `inputPos = M(outputPos)` must have
    // supplied input up to frame `M(o + outputLatency()) + inputLatency()`
    // — see dsp/clip/clip_renderer.cpp for a worked, non-uniform example.
    [[nodiscard]] virtual std::size_t inputLatency() const noexcept = 0;
    [[nodiscard]] virtual std::size_t outputLatency() const noexcept = 0;

    // The algorithm's internal analysis hop size. A caller planning where
    // to stop process() calls and hand off to finish() should leave
    // roughly this many output frames for finish() to drain, matching the
    // reference library's own recommended usage.
    [[nodiscard]] virtual std::size_t intervalFrames() const noexcept = 0;

    // Minimum input frames seek() needs, for a stream whose *initial*
    // input/output playback ratio (input frames per output frame) is
    // `playbackRatio`. Only used to size the seek() call; the ratio need
    // not be exact for a non-uniform time-map, just a reasonable estimate.
    [[nodiscard]] virtual std::size_t seekFrames(double playbackRatio) const noexcept = 0;

    // Starts a new stream: `inputChannels` (>= seekFrames(playbackRatio)
    // frames, zero-padded by the caller if less is available, e.g. a clip
    // shorter than the algorithm's own latency) provides pre-roll context
    // so the stream's first process() output begins exactly at the
    // position that context implies (the very start of the source, for a
    // caller seeking with the source's own first frames). Call exactly
    // once per stream, before any process()/finish() call.
    virtual void seek(std::span<const float* const> inputChannels, std::size_t seekFrames) = 0;

    // Continues the current stream: `inputFrames` of new input (following
    // on, in the source's own timeline, from wherever the last seek()/
    // process() call's input left off) produce `outputFrames` of output.
    // Multi-channel by design (Fase 5 revision of this interface): a real
    // time-stretch/pitch-shift algorithm needs phase coherence across
    // channels, which calling a mono process() once per channel cannot
    // provide. `inputChannels`/`outputChannels` must each have exactly the
    // channel count passed to prepare().
    //
    // `TimeStretchParameters::stretchRatio` is not read back here: the
    // effective ratio of a given call is whatever inputFrames/outputFrames
    // implies for that call — see the class comment for why a caller
    // following a non-uniform time-map must size inputFrames using
    // inputLatency()/outputLatency(), not just its own naive local ratio.
    //
    // Returns the number of frames actually written per channel (normally
    // outputFrames).
    virtual std::size_t process(std::span<const float* const> inputChannels, std::size_t inputFrames,
                                 std::span<float* const> outputChannels, std::size_t outputFrames) = 0;

    // Drains the remaining internal state into up to `outputFrames` of
    // additional output, using no further real input (silence-padded
    // internally as needed) — avoids the click a plain process() call
    // would introduce by assuming real future input exists when it
    // doesn't. Call once, after the last process() call of a stream,
    // before the next seek(). Returns the number of frames actually
    // written (normally outputFrames).
    virtual std::size_t finish(std::span<float* const> outputChannels, std::size_t outputFrames) = 0;

    virtual void reset() = 0;
};

}  // namespace daw::dsp::timestretch
