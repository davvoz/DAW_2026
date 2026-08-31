#include "dsp/clip/clip_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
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

constexpr double kMaxRenderSeconds = 30.0 * 60.0;

const float* readPaddedOrDirect(const AudioSampleBuffer& source, std::size_t channel, std::size_t start,
                                 std::size_t count, std::size_t validEnd, std::vector<float>& scratch) {
    const std::size_t realAvailable = validEnd > start ? std::min(count, validEnd - start) : 0;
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

struct TrimFrames {
    std::size_t offsetFrames{0};
    std::size_t trimmedFrames{0};
};

TrimFrames computeTrimFrames(const AudioSampleBuffer& source, double offsetSeconds,
                              const std::optional<double>& lengthSeconds) {
    const auto sourceFrames = source.numFrames();
    const auto offsetFrames =
        std::min(static_cast<std::size_t>(std::max(0.0, offsetSeconds) * source.sampleRate), sourceFrames);
    const auto availableFrames = sourceFrames - offsetFrames;
    const auto trimmedFrames =
        lengthSeconds.has_value()
            ? std::min(availableFrames, static_cast<std::size_t>(std::max(0.0, *lengthSeconds) * source.sampleRate))
            : availableFrames;
    return {offsetFrames, trimmedFrames};
}

// Runs `source` through the stretch algorithm to produce `outputTotalFrames` of output, mapping each
// output frame back to a source frame via `mapOutputFrameToInputFrame` (frames relative to
// `sourceOffsetFrames`). Used both for tempo-synced warping and for plain pitch-shifting (identity map).
std::shared_ptr<const AudioSampleBuffer> renderThroughStretch(
    const AudioSampleBuffer& source, std::size_t sourceOffsetFrames, std::size_t trimEndFrame,
    std::size_t outputTotalFrames, double pitchShiftSemitones, daw::core::warping::WarpMode stretchMode,
    ITimeStretchAlgorithm& stretchAlgorithm, const std::function<double(double)>& mapOutputFrameToInputFrame) {
    const auto numChannels = source.numChannels();
    const double sampleRate = source.sampleRate;

    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = sampleRate;
    result->channels.assign(numChannels, std::vector<float>(outputTotalFrames, 0.0f));
    if (outputTotalFrames == 0) {
        return result;
    }

    stretchAlgorithm.prepare(sampleRate, static_cast<std::uint32_t>(numChannels), stretchMode);
    stretchAlgorithm.setParameters(TimeStretchParameters{.pitchShiftSemitones = pitchShiftSemitones});

    const RenderPlan plan = planWarpRender(outputTotalFrames, stretchAlgorithm.inputLatency(),
                                            stretchAlgorithm.outputLatency(),
                                            std::max<std::size_t>(1, stretchAlgorithm.intervalFrames()),
                                            mapOutputFrameToInputFrame);

    {
        std::vector<std::vector<float>> seekScratch(numChannels);
        std::vector<const float*> seekPointers(numChannels);
        for (std::size_t c = 0; c < numChannels; ++c) {
            seekPointers[c] =
                readPaddedOrDirect(source, c, sourceOffsetFrames, plan.seekFrames, trimEndFrame, seekScratch[c]);
        }
        stretchAlgorithm.seek(std::span<const float* const>(seekPointers.data(), numChannels), plan.seekFrames);
    }

    std::vector<const float*> inputPointers(numChannels);
    std::vector<float*> outputPointers(numChannels);
    std::vector<std::vector<float>> inputScratch(numChannels);

    for (const RenderChunk& chunk : plan.chunks) {
        const std::size_t chunkInputFrames = chunk.inputEnd - chunk.inputStart;
        for (std::size_t c = 0; c < numChannels; ++c) {
            inputPointers[c] = readPaddedOrDirect(source, c, sourceOffsetFrames + chunk.inputStart, chunkInputFrames,
                                                    trimEndFrame, inputScratch[c]);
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

std::shared_ptr<const AudioSampleBuffer> renderWarped(const AudioClip& clip, ITimeStretchAlgorithm& stretchAlgorithm,
                                                        const TempoMap* tempoMap) {
    if (tempoMap == nullptr) {
        return clip.source;
    }

    const AudioSampleBuffer& source = *clip.source;
    const double sampleRate = source.sampleRate;

    const TrimFrames trim = computeTrimFrames(source, clip.sourceOffsetSeconds, clip.sourceLengthSeconds);
    const std::size_t trimEndFrame = trim.offsetFrames + trim.trimmedFrames;
    const double nativeDurationSeconds = static_cast<double>(trim.trimmedFrames) / sampleRate;

    const double clipStartBeat = tempoMap->secondsToBeat(clip.startPositionSeconds);

    const double beatAtZero = clip.warpMarkers.audioTimeToBeat(0.0);
    const double totalClipBeats = clip.warpMarkers.audioTimeToBeat(nativeDurationSeconds) - beatAtZero;
    const double outputDurationSeconds =
        tempoMap->beatToSeconds(clipStartBeat + totalClipBeats) - clip.startPositionSeconds;
    const auto outputTotalFrames =
        static_cast<std::size_t>(std::clamp(outputDurationSeconds, 0.0, kMaxRenderSeconds) * sampleRate);

    const auto mapOutputFrameToInputFrame = [&](double outputFrame) -> double {
        const double projectSeconds = clip.startPositionSeconds + outputFrame / sampleRate;
        const double beat = tempoMap->secondsToBeat(projectSeconds) - clipStartBeat + beatAtZero;
        return clip.warpMarkers.beatToAudioTime(beat) * sampleRate;
    };

    return renderThroughStretch(source, trim.offsetFrames, trimEndFrame, outputTotalFrames, clip.pitchSemitones,
                                 clip.warpMarkers.stretchMode, stretchAlgorithm, mapOutputFrameToInputFrame);
}

// Transposes a non-warped clip without changing its duration: output frame N maps to input frame N
// (relative to the trim offset), so the stretch algorithm applies pitch shift only.
std::shared_ptr<const AudioSampleBuffer> renderPitchShiftOnly(const AudioClip& clip,
                                                                 ITimeStretchAlgorithm& stretchAlgorithm) {
    const AudioSampleBuffer& source = *clip.source;
    const TrimFrames trim = computeTrimFrames(source, clip.sourceOffsetSeconds, clip.sourceLengthSeconds);
    const auto identityMap = [](double outputFrame) { return outputFrame; };
    return renderThroughStretch(source, trim.offsetFrames, trim.offsetFrames + trim.trimmedFrames,
                                 trim.trimmedFrames, clip.pitchSemitones, daw::core::warping::WarpMode::Complex,
                                 stretchAlgorithm, identityMap);
}

struct FrameRange {
    std::size_t start{0};
    std::size_t end{0};
};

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

std::shared_ptr<const AudioSampleBuffer> bakeLoopCrossfade(const AudioSampleBuffer& content, FrameRange range) {
    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = content.sampleRate;
    result->channels.resize(content.numChannels());

    if (range.end <= range.start) {
        return result;
    }

    const std::size_t length = range.end - range.start;
    const std::size_t maxCrossfade = std::min(kMaxCrossfadeFrames, length / 2);
    const std::size_t availableAfterLoop = content.numFrames() > range.end ? content.numFrames() - range.end : 0;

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

std::shared_ptr<const AudioSampleBuffer> applyTrim(const AudioSampleBuffer& source, double offsetSeconds,
                                                     const std::optional<double>& lengthSeconds) {
    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = source.sampleRate;
    result->channels.resize(source.numChannels());

    const std::size_t sourceFrames = source.numFrames();
    const auto offsetFrames = std::min(static_cast<std::size_t>(std::max(0.0, offsetSeconds) * source.sampleRate),
                                        sourceFrames);
    const std::size_t availableFrames = sourceFrames - offsetFrames;
    const std::size_t lengthFrames =
        lengthSeconds.has_value()
            ? std::min(availableFrames, static_cast<std::size_t>(std::max(0.0, *lengthSeconds) * source.sampleRate))
            : availableFrames;

    for (std::size_t c = 0; c < source.numChannels(); ++c) {
        const auto begin = source.channels[c].begin() + static_cast<std::ptrdiff_t>(offsetFrames);
        result->channels[c].assign(begin, begin + static_cast<std::ptrdiff_t>(lengthFrames));
    }
    return result;
}

std::shared_ptr<const AudioSampleBuffer> applyFades(const AudioSampleBuffer& input, double fadeInSeconds,
                                                      double fadeOutSeconds) {
    auto result = std::make_shared<AudioSampleBuffer>();
    result->sampleRate = input.sampleRate;
    result->channels = input.channels;

    const std::size_t numFrames = input.numFrames();
    if (numFrames == 0) {
        return result;
    }

    auto fadeInFrames = std::min(static_cast<std::size_t>(std::max(0.0, fadeInSeconds) * input.sampleRate), numFrames);
    auto fadeOutFrames =
        std::min(static_cast<std::size_t>(std::max(0.0, fadeOutSeconds) * input.sampleRate), numFrames);
    if (fadeInFrames + fadeOutFrames > numFrames) {
        const double scale = static_cast<double>(numFrames) / static_cast<double>(fadeInFrames + fadeOutFrames);
        fadeInFrames = static_cast<std::size_t>(static_cast<double>(fadeInFrames) * scale);
        fadeOutFrames = static_cast<std::size_t>(static_cast<double>(fadeOutFrames) * scale);
    }

    for (std::size_t c = 0; c < result->numChannels(); ++c) {
        for (std::size_t i = 0; i < fadeInFrames; ++i) {
            result->channels[c][i] *= static_cast<float>(i) / static_cast<float>(fadeInFrames);
        }
        for (std::size_t i = numFrames - fadeOutFrames; i < numFrames; ++i) {
            const std::size_t distFromEnd = numFrames - i;
            result->channels[c][i] *= static_cast<float>(distFromEnd) / static_cast<float>(fadeOutFrames);
        }
    }
    return result;
}

}

std::shared_ptr<const AudioSampleBuffer> prepareClipBuffer(const AudioClip& clip,
                                                             ITimeStretchAlgorithm& stretchAlgorithm,
                                                             const TempoMap* tempoMap) {
    if (!clip.source || clip.source->numChannels() == 0 || clip.source->numFrames() == 0) {

        auto empty = std::make_shared<AudioSampleBuffer>();
        if (clip.source) {
            empty->sampleRate = clip.source->sampleRate;
            empty->channels.resize(clip.source->numChannels());
        }
        return empty;
    }

    const bool isTrimmed = clip.sourceOffsetSeconds > 0.0 || clip.sourceLengthSeconds.has_value();
    std::shared_ptr<const AudioSampleBuffer> content;
    if (clip.warpEnabled) {
        content = renderWarped(clip, stretchAlgorithm, tempoMap);
    } else if (clip.pitchSemitones != 0.0) {
        content = renderPitchShiftOnly(clip, stretchAlgorithm);
    } else {
        content = isTrimmed ? applyTrim(*clip.source, clip.sourceOffsetSeconds, clip.sourceLengthSeconds) : clip.source;
    }

    const std::shared_ptr<const AudioSampleBuffer> looped =
        clip.loopEnabled ? bakeLoopCrossfade(*content, resolveLoopFrameRange(clip, *content, tempoMap)) : content;

    if (clip.fadeInSeconds <= 0.0 && clip.fadeOutSeconds <= 0.0) {
        return looped;
    }
    return applyFades(*looped, clip.fadeInSeconds, clip.fadeOutSeconds);
}

}
