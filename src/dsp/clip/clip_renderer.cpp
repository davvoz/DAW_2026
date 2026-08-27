#include "dsp/clip/clip_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "dsp/clip/warp_render_plan.hpp"
#include "dsp/looping/loop_crossfade.hpp"

namespace daw::dsp::clip {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::tempo::TempoMap;
using daw::dsp::timestretch::ITimeStretchAlgorithm;
using daw::dsp::timestretch::TimeStretchParameters;

namespace {

constexpr std::size_t kMaxCrossfadeFrames = 512;

// Safety bound on rendered output duration: a warp marker dragged close to
// an adjacent one can make WarpMarkerTrack's linear mapping extrapolate to
// an enormous implied duration for a normal, short source clip (measured
// during the Fase 9 Design Review: a couple of adjacent markers implying
// gigabytes of output for a few seconds of source audio). Generous for any
// real project (a single clip longer than 4 hours is not a realistic
// use case) while bounding worst-case memory from an ordinary editing
// mistake. See ARCHITECTURE.md Fase 9 Design Review, difetto C19.
constexpr double kMaxRenderSeconds = 4.0 * 3600.0;

// Reads `count` frames of `source` starting at `start`, zero-padding
// beyond the source's own end, into a caller-provided scratch buffer, and
// returns a pointer to it. Zero-padding (not clamping the read count) is
// required whenever `start + count` extends past `source.numFrames()` —
// which legitimately happens near the tail of a render, since the stretch
// algorithm needs lookahead beyond the clip's own end. An earlier version
// clamped instead, which starved process() of the frames it needs and
// produced a growing timing drift (Fase 9 Design Review, fourth pass,
// difetto C1-bis); zero-padding instead matches the reference example's
// own `inWav.resize(inputIndex)`.
const float* readPaddedOrDirect(const AudioSampleBuffer& source, std::size_t channel, std::size_t start,
                                 std::size_t count, std::vector<float>& scratch) {
    const std::size_t nativeFrames = source.numFrames();
    const std::size_t realAvailable = nativeFrames > start ? std::min(count, nativeFrames - start) : 0;
    if (realAvailable >= count) {
        return source.channels[channel].data() + start;
    }
    scratch.assign(count, 0.0f);
    if (realAvailable > 0) {
        std::copy(source.channels[channel].data() + start, source.channels[channel].data() + start + realAvailable,
                   scratch.begin());
    }
    return scratch.data();
}

// Time-stretches `clip.source` so its beats (per clip.warpMarkers) land on
// the project's beats (per tempoMap). The output buffer's frame N always
// corresponds to project time clip.startPositionSeconds + N/sampleRate —
// decisione 2 di Fase 9.
//
// Uses the seek()/process()/finish() streaming lifecycle (see
// i_time_stretch_algorithm.hpp) with a *non-uniform* time-map, planned by
// planWarpRender() (warp_render_plan.hpp) — a pure, audio-free function
// extracted specifically so the index arithmetic here can be unit-tested
// directly, without a DSP library, after three consecutive review rounds
// found real bugs in this exact arithmetic that render-level (audio)
// tests kept missing. See ARCHITECTURE.md Fase 9 Design Review for the
// full history of every earlier, rejected design.
std::shared_ptr<const AudioSampleBuffer> renderWarped(const AudioClip& clip, ITimeStretchAlgorithm& stretchAlgorithm,
                                                        const TempoMap* tempoMap) {
    if (tempoMap == nullptr) {
        return clip.source;  // documented fallback: cannot warp without a project tempo map
    }

    const AudioSampleBuffer& source = *clip.source;
    const auto numChannels = source.numChannels();
    const double sampleRate = source.sampleRate;
    const auto nativeFrames = source.numFrames();
    const double nativeDurationSeconds = static_cast<double>(nativeFrames) / sampleRate;

    const double clipStartBeat = tempoMap->secondsToBeat(clip.startPositionSeconds);
    // Anchor: `beatAtZero` is the warp mapping's own beat value at audio
    // time 0 (not necessarily 0 itself — the first marker need not sit at
    // audio-time 0, e.g. a recording with pre-roll before its first
    // marked transient). Every subsequent beat computed against this
    // mapping must be expressed relative to that anchor, or output frame
    // 0 stops corresponding to source frame 0: an earlier version omitted
    // `+ beatAtZero` in the per-output-frame mapping below (it was applied
    // only in this outer duration calculation), which silently dropped
    // exactly `beatToAudioTime(beatAtZero)` seconds from the *start* of
    // every clip whose first marker isn't at audio-time 0 — the ordinary
    // case for any file with pre-roll. See ARCHITECTURE.md Fase 9 Design
    // Review, difetto C20.
    const double beatAtZero = clip.warpMarkers.audioTimeToBeat(0.0);
    const double totalClipBeats = clip.warpMarkers.audioTimeToBeat(nativeDurationSeconds) - beatAtZero;
    const double outputDurationSeconds =
        tempoMap->beatToSeconds(clipStartBeat + totalClipBeats) - clip.startPositionSeconds;
    const auto outputTotalFrames =
        static_cast<std::size_t>(std::clamp(outputDurationSeconds, 0.0, kMaxRenderSeconds) * sampleRate);

    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = sampleRate;
    result->channels.assign(numChannels, std::vector<float>(outputTotalFrames, 0.0f));
    if (outputTotalFrames == 0) {
        return result;
    }

    stretchAlgorithm.prepare(sampleRate, static_cast<std::uint32_t>(numChannels), clip.warpMarkers.stretchMode);
    stretchAlgorithm.setParameters(TimeStretchParameters{});

    // Output-domain position (frames from render start) -> input-domain
    // (source) position, in fractional frames: project time -> project
    // beat -> clip-local beat (anchored via + beatAtZero, see above) ->
    // clip audio-time -> source frame.
    const auto mapOutputFrameToInputFrame = [&](double outputFrame) -> double {
        const double projectSeconds = clip.startPositionSeconds + outputFrame / sampleRate;
        const double beat = tempoMap->secondsToBeat(projectSeconds) - clipStartBeat + beatAtZero;
        return clip.warpMarkers.beatToAudioTime(beat) * sampleRate;
    };

    const RenderPlan plan = planWarpRender(outputTotalFrames, stretchAlgorithm.inputLatency(),
                                            stretchAlgorithm.outputLatency(),
                                            std::max<std::size_t>(1, stretchAlgorithm.intervalFrames()),
                                            mapOutputFrameToInputFrame);

    {
        std::vector<std::vector<float>> seekScratch(numChannels);
        std::vector<const float*> seekPointers(numChannels);
        for (std::size_t c = 0; c < numChannels; ++c) {
            seekPointers[c] = readPaddedOrDirect(source, c, 0, plan.seekFrames, seekScratch[c]);
        }
        stretchAlgorithm.seek(std::span<const float* const>(seekPointers.data(), numChannels), plan.seekFrames);
    }

    std::vector<const float*> inputPointers(numChannels);
    std::vector<float*> outputPointers(numChannels);
    std::vector<std::vector<float>> inputScratch(numChannels);

    for (const RenderChunk& chunk : plan.chunks) {
        const std::size_t chunkInputFrames = chunk.inputEnd - chunk.inputStart;
        for (std::size_t c = 0; c < numChannels; ++c) {
            inputPointers[c] = readPaddedOrDirect(source, c, chunk.inputStart, chunkInputFrames, inputScratch[c]);
            outputPointers[c] = result->channels[c].data() + chunk.outputStart;
        }
        stretchAlgorithm.process(std::span<const float* const>(inputPointers.data(), numChannels), chunkInputFrames,
                                  std::span<float* const>(outputPointers.data(), numChannels),
                                  chunk.outputEnd - chunk.outputStart);
    }

    if (plan.finishOutputFrames > 0) {
        std::vector<float*> tailPointers(numChannels);
        for (std::size_t c = 0; c < numChannels; ++c) {
            tailPointers[c] = result->channels[c].data() + (outputTotalFrames - plan.finishOutputFrames);
        }
        stretchAlgorithm.finish(std::span<float* const>(tailPointers.data(), numChannels), plan.finishOutputFrames);
    }

    return result;
}

struct FrameRange {
    std::size_t start{0};
    std::size_t end{0};
};

// Resolves clip.loopRegion into a frame range within `content` (already
// indexed in project seconds from the clip's start — see renderWarped's
// contract above, or clip.source directly for an unwarped clip).
// `loopRegion.mode` — not `clip.warpEnabled` — is the discriminant, exactly
// as documented on AudioClip: BeatSync means the stored positions are
// clip-local beats (needing a TempoMap to resolve), FreeSync means they are
// already clip-local seconds. An earlier version branched on warpEnabled
// instead, silently misinterpreting seconds as beats for a warped clip
// whose loop happens to be FreeSync (see ARCHITECTURE.md Fase 9 Design
// Review, difetto C9).
FrameRange resolveLoopFrameRange(const AudioClip& clip, const AudioSampleBuffer& content, const TempoMap* tempoMap) {
    const double sampleRate = content.sampleRate;
    double startSeconds{};
    double endSeconds{};

    if (clip.loopRegion.mode == daw::core::looping::LoopSyncMode::FreeSync || tempoMap == nullptr) {
        startSeconds = clip.loopRegion.startPosition;
        endSeconds = clip.loopRegion.endPosition;
    } else {
        const double clipStartBeat = tempoMap->secondsToBeat(clip.startPositionSeconds);
        startSeconds = tempoMap->beatToSeconds(clipStartBeat + clip.loopRegion.startPosition) -
                        clip.startPositionSeconds;
        endSeconds =
            tempoMap->beatToSeconds(clipStartBeat + clip.loopRegion.endPosition) - clip.startPositionSeconds;
    }

    const auto start = std::min(static_cast<std::size_t>(std::max(0.0, startSeconds) * sampleRate), content.numFrames());
    const auto end = std::min(static_cast<std::size_t>(std::max(0.0, endSeconds) * sampleRate), content.numFrames());
    return FrameRange{start, end};
}

// Bakes a seamless loop from content[range.start, range.end) into a buffer
// of the caller's choosing.
//
// Preferred path: uses the real audio immediately *after* range.end (still
// available in `content` whenever the clip extends past the loop region)
// as the crossfade's "tail", blended into the loop's own head. This keeps
// the loop's length exactly `range.end - range.start` — essential for a
// BeatSync loop, which must stay exactly N beats — and makes the seam a
// genuine splice into whatever would have played next, so
// loop[length-1] -> loop[0] is continuous (loop[0] after baking starts at
// content[range.end], immediately following content[range.end-1] ==
// loop[length-1]) instead of jumping backward into the loop's own middle.
//
// An earlier version blended the loop's *own* last crossfadeFrames into its
// own first crossfadeFrames, which left the true tail sample unchanged and
// produced a discontinuity of exactly `crossfadeFrames` samples at every
// repeat (measured: a ~511-sample backward jump) — the crossfade masked
// nothing, it just moved the click. See ARCHITECTURE.md Fase 9 Design
// Review, difetto C4.
//
// If the full crossfade length isn't available after the loop point
// (region runs to, or nearly to, the end of `content`): plays with a hard
// cut at the seam instead of shortening the loop. The loop's length must
// stay exactly `range.end - range.start` — crucial for a BeatSync loop,
// which must remain exactly N beats; shortening it (an earlier version
// truncated by the crossfade length in this case) drifts the whole
// playback out of musical sync a little more on every repeat, a worse
// defect than an occasional click. See ARCHITECTURE.md Fase 9 Design
// Review, difetto C18.
std::shared_ptr<const AudioSampleBuffer> bakeLoopCrossfade(const AudioSampleBuffer& content, FrameRange range) {
    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = content.sampleRate;
    result->channels.resize(content.numChannels());

    if (range.end <= range.start) {
        return result;  // degenerate loop region -> empty buffer, documented
    }

    const std::size_t length = range.end - range.start;
    const std::size_t maxCrossfade = std::min(kMaxCrossfadeFrames, length / 2);
    const std::size_t availableAfterLoop = content.numFrames() > range.end ? content.numFrames() - range.end : 0;
    // Only crossfade if the *full* requested length of real material is
    // available after the loop — not merely "more than zero" frames. An
    // earlier version used any availableAfterLoop > 0, so a loop ending
    // just 1-3 frames before the end of `content` (a common case:
    // beat-to-frame rounding on a BeatSync loop) degenerated into an
    // almost-instant blend spanning a handful of samples instead of a
    // proper crossfade — a click at every repeat, the exact artifact this
    // function exists to remove. See ARCHITECTURE.md Fase 9 Design Review,
    // difetto C6.
    const bool canCrossfade = maxCrossfade > 0 && availableAfterLoop >= maxCrossfade;

    const auto begin = [&](std::size_t c) { return content.channels[c].begin(); };
    const auto at = [&](std::size_t c, std::size_t frame) { return begin(c) + static_cast<std::ptrdiff_t>(frame); };

    for (std::size_t c = 0; c < content.numChannels(); ++c) {
        std::vector<float> loop(at(c, range.start), at(c, range.end));
        if (canCrossfade) {
            const std::vector<float> tail(at(c, range.end), at(c, range.end + maxCrossfade));
            const std::vector<float> head(loop.begin(), loop.begin() + static_cast<std::ptrdiff_t>(maxCrossfade));
            std::vector<float> blended(maxCrossfade);
            daw::dsp::looping::applyEqualPowerCrossfade(tail, head, blended);
            std::copy(blended.begin(), blended.end(), loop.begin());
        }
        result->channels[c] = std::move(loop);
    }
    return result;
}

}  // namespace

std::shared_ptr<const AudioSampleBuffer> prepareClipBuffer(const AudioClip& clip,
                                                             ITimeStretchAlgorithm& stretchAlgorithm,
                                                             const TempoMap* tempoMap) {
    if (!clip.source || clip.source->numChannels() == 0 || clip.source->numFrames() == 0) {
        // Preserve channel count and sample rate even for a degenerate
        // source (e.g. a file that decoded to zero frames): an earlier
        // version returned a fully default-constructed buffer here (0
        // channels, 44100 Hz regardless of the source), which made
        // ClipPlayerNode::numOutputChannels() == 0 and broke
        // GraphEngine::build() for the *entire* graph, not just this
        // clip — the same class of bug bakeLoopCrossfade() below was
        // already fixed for. See ARCHITECTURE.md Fase 9 Design Review,
        // difetto C5-bis.
        auto empty = std::make_shared<AudioSampleBuffer>();
        if (clip.source) {
            empty->sampleRate = clip.source->sampleRate;
            empty->channels.resize(clip.source->numChannels());
        }
        return empty;
    }

    const std::shared_ptr<const AudioSampleBuffer> content =
        clip.warpEnabled ? renderWarped(clip, stretchAlgorithm, tempoMap) : clip.source;

    if (!clip.loopEnabled) {
        return content;
    }

    return bakeLoopCrossfade(*content, resolveLoopFrameRange(clip, *content, tempoMap));
}

}  // namespace daw::dsp::clip
