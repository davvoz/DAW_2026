#include "dsp/clip/clip_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "core/tempo/tempo_map.hpp"
#include "dsp/spectral/fft.hpp"
#include "dsp/timestretch/signalsmith_time_stretch.hpp"

namespace daw::dsp::clip {
namespace {

using daw::core::clip::AudioClip;
using daw::core::clip::AudioSampleBuffer;
using daw::core::tempo::TempoMap;
using daw::core::tempo::TempoPoint;
using daw::core::warping::WarpMarker;
using daw::dsp::timestretch::SignalsmithTimeStretch;
using daw::dsp::timestretch::TimeStretchMode;

constexpr double kSampleRate = 44100.0;

std::shared_ptr<AudioSampleBuffer> makeSineBuffer(double frequencyHz, double durationSeconds) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    const auto numSamples = static_cast<std::size_t>(durationSeconds * kSampleRate);
    std::vector<float> channel(numSamples);
    for (std::size_t i = 0; i < numSamples; ++i) {
        channel[i] =
            static_cast<float>(std::sin(2.0 * std::numbers::pi * frequencyHz * static_cast<double>(i) / kSampleRate));
    }
    buffer->channels.push_back(std::move(channel));
    return buffer;
}

std::size_t largestPowerOfTwoAtMost(std::size_t value) {
    std::size_t p = 1;
    while (p * 2 <= value) {
        p *= 2;
    }
    return p;
}

double dominantFrequency(std::span<const float> signal, double sampleRate, double startSeconds,
                          double windowSeconds) {
    const auto start = static_cast<std::size_t>(startSeconds * sampleRate);
    const std::size_t windowSize = largestPowerOfTwoAtMost(static_cast<std::size_t>(windowSeconds * sampleRate));
    if (start + windowSize > signal.size()) {
        return -1.0;
    }

    std::vector<std::complex<float>> buffer(windowSize);
    for (std::size_t i = 0; i < windowSize; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                                                static_cast<double>(windowSize - 1));
        buffer[i] = std::complex<float>(signal[start + i] * static_cast<float>(w), 0.0f);
    }
    daw::dsp::spectral::forwardFft(buffer);

    std::size_t peakBin = 0;
    float peakMagnitude = 0.0f;
    for (std::size_t bin = 1; bin < windowSize / 2; ++bin) {
        const float magnitude = std::abs(buffer[bin]);
        if (magnitude > peakMagnitude) {
            peakMagnitude = magnitude;
            peakBin = bin;
        }
    }
    return static_cast<double>(peakBin) * sampleRate / static_cast<double>(windowSize);
}

TEST(ClipRendererTest, UnwarpedClipReturnsSourceUnchanged) {
    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 1.0);
    clip.warpEnabled = false;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    EXPECT_EQ(result, clip.source);
}

TEST(ClipRendererTest, WarpedIdentityPreservesDurationAndPitch) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 2.0);
    clip.warpEnabled = true;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    ASSERT_EQ(result->numChannels(), 1u);
    EXPECT_NEAR(static_cast<double>(result->numFrames()) / kSampleRate, 2.0, 0.05);
    EXPECT_NEAR(dominantFrequency(result->channels[0], kSampleRate, 0.5, 1.0), 440.0, 20.0);
}

TEST(ClipRendererTest, NonUniformWarpCompressesOneSegmentWhilePreservingPitch) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 3.0);
    clip.warpEnabled = true;

    clip.warpMarkers.insertMarker(WarpMarker{3.0, 2.0});

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    EXPECT_NEAR(static_cast<double>(result->numFrames()) / kSampleRate, 2.0, 0.05);

    EXPECT_NEAR(dominantFrequency(result->channels[0], kSampleRate, 0.1, 0.7), 440.0, 25.0);
    EXPECT_NEAR(dominantFrequency(result->channels[0], kSampleRate, 1.1, 0.7), 440.0, 25.0);
}

std::shared_ptr<AudioSampleBuffer> makeBurstBuffer(double positionSeconds, double totalSeconds) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    const auto totalFrames = static_cast<std::size_t>(totalSeconds * kSampleRate);
    const auto burstFrames = static_cast<std::size_t>(0.008 * kSampleRate);
    std::vector<float> channel(totalFrames, 0.0f);
    const auto start = static_cast<std::size_t>(positionSeconds * kSampleRate);
    for (std::size_t i = start; i < std::min(start + burstFrames, totalFrames); ++i) {
        channel[i] = 1.0f;
    }
    buffer->channels.push_back(std::move(channel));
    return buffer;
}

double findOnsetAfter(std::span<const float> signal, double fromSeconds, double sampleRate, float threshold) {
    for (std::size_t i = static_cast<std::size_t>(std::max(0.0, fromSeconds) * sampleRate); i < signal.size(); ++i) {
        if (std::abs(signal[i]) > threshold) {
            return static_cast<double>(i) / sampleRate;
        }
    }
    return -1.0;
}

TEST(ClipRendererTest, TransientAtAWarpMarkerLandsWithinFiveMillisecondsOfItsMappedPosition) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 120.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip clip;
    clip.source = makeBurstBuffer(1.0, 2.0);
    clip.warpEnabled = true;
    clip.warpMarkers.moveMarker(1, WarpMarker{1.0, 1.0});
    clip.warpMarkers.insertMarker(WarpMarker{2.0, 3.0});

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    const double onset = findOnsetAfter(result->channels[0], 0.0, kSampleRate, 0.5f);
    ASSERT_GE(onset, 0.0) << "no transient found in the rendered output";
    EXPECT_NEAR(onset, 0.5, 0.005);
}

TEST(ClipRendererTest, UnanchoredWarpMarkersDoNotDropAudioFromTheClipHead) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    constexpr double kTotalSeconds = 3.0;
    const auto totalFrames = static_cast<std::size_t>(kTotalSeconds * kSampleRate);
    const auto burstFrames = static_cast<std::size_t>(0.008 * kSampleRate);
    std::vector<float> channel(totalFrames, 0.0f);
    for (double t : {0.0, 0.5, 1.5, 2.5}) {
        const auto start = static_cast<std::size_t>(t * kSampleRate);
        for (std::size_t i = start; i < std::min(start + burstFrames, totalFrames); ++i) {
            channel[i] = 1.0f;
        }
    }
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.warpEnabled = true;
    clip.warpMarkers.moveMarker(0, WarpMarker{0.5, 0.0});
    clip.warpMarkers.moveMarker(1, WarpMarker{1.5, 1.0});

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    double searchFrom = 0.0;
    for (double expected : {0.0, 0.5, 1.5, 2.5}) {
        const double onset = findOnsetAfter(result->channels[0], searchFrom, kSampleRate, 0.5f);
        ASSERT_GE(onset, 0.0) << "transient expected near " << expected << "s not found";
        EXPECT_NEAR(onset, expected, 0.01);
        searchFrom = onset + 0.1;
    }
}

TEST(ClipRendererTest, WarpedFullScaleToneReachesExpectedLevelAcrossDurationsAndWarpModes) {

    TempoMap tempoMap;

    constexpr double kExpectedRms = 0.70710678;

    for (TimeStretchMode mode : {TimeStretchMode::Beats, TimeStretchMode::Tones, TimeStretchMode::Texture,
                                  TimeStretchMode::Complex, TimeStretchMode::ComplexPro}) {
        for (double durationSeconds : {0.005, 0.01, 0.02, 0.05, 0.1, 0.2}) {
            AudioClip clip;
            clip.source = makeSineBuffer(440.0, durationSeconds);
            clip.warpEnabled = true;
            clip.warpMarkers.stretchMode = mode;

            SignalsmithTimeStretch stretch;
            const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

            ASSERT_GT(result->numFrames(), 0u) << "mode=" << static_cast<int>(mode) << " duration=" << durationSeconds;
            double sumSquares = 0.0;
            for (float sample : result->channels[0]) {
                sumSquares += static_cast<double>(sample) * sample;
            }
            const double rms = std::sqrt(sumSquares / static_cast<double>(result->numFrames()));

            EXPECT_NEAR(rms, kExpectedRms, 0.35)
                << "mode=" << static_cast<int>(mode) << " duration=" << durationSeconds << "s rms=" << rms;
        }
    }
}

TEST(ClipRendererTest, WarpedClipTailStaysWithinThreeDbOfItsOwnMidClipLevel) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 2.0);
    clip.warpEnabled = true;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    const auto totalFrames = result->numFrames();
    ASSERT_GT(totalFrames, static_cast<std::size_t>(0.2 * kSampleRate));
    const auto tailFrames = static_cast<std::size_t>(0.04 * kSampleRate);
    const auto midStart = totalFrames / 2 - tailFrames / 2;

    const auto rmsOf = [&](std::size_t start, std::size_t count) {
        double sumSquares = 0.0;
        for (std::size_t i = start; i < start + count; ++i) {
            sumSquares += static_cast<double>(result->channels[0][i]) * result->channels[0][i];
        }
        return std::sqrt(sumSquares / static_cast<double>(count));
    };

    const double tailRms = rmsOf(totalFrames - tailFrames, tailFrames);
    const double midRms = rmsOf(midStart, tailFrames);
    ASSERT_GT(midRms, 0.0);
    const double ratioDb = 20.0 * std::log10(tailRms / midRms);
    EXPECT_GT(ratioDb, -3.0) << "tail/mid ratio " << ratioDb << " dB exceeds the accepted fall-off";
}

TEST(ClipRendererTest, ShortWarpedClipBelowOldSeekThresholdIsNotSilent) {

    TempoMap tempoMap;
    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 0.08);
    clip.warpEnabled = true;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    ASSERT_GT(result->numFrames(), 0u);
    double sumSquares = 0.0;
    for (float sample : result->channels[0]) {
        sumSquares += static_cast<double>(sample) * sample;
    }
    const double rms = std::sqrt(sumSquares / static_cast<double>(result->numFrames()));
    EXPECT_GT(rms, 0.1) << "short clip rendered as silence";
}

TEST(ClipRendererTest, NonIntegerLengthClipTailIsNotMuted) {

    TempoMap tempoMap;

    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 1.37);
    clip.warpEnabled = true;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    const auto totalFrames = result->numFrames();
    ASSERT_GT(totalFrames, static_cast<std::size_t>(0.2 * kSampleRate));
    const auto tailStart = totalFrames - static_cast<std::size_t>(0.2 * kSampleRate);
    double sumSquares = 0.0;
    for (std::size_t i = tailStart; i < totalFrames; ++i) {
        sumSquares += static_cast<double>(result->channels[0][i]) * result->channels[0][i];
    }
    const double tailRms = std::sqrt(sumSquares / static_cast<double>(totalFrames - tailStart));
    EXPECT_GT(tailRms, 0.1) << "tail of a non-integer-length clip rendered as silence";
}

TEST(ClipRendererTest, DenselyWarpMarkedClipDoesNotRenderAsDigitalSilence) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 4.0);
    clip.warpEnabled = true;
    for (double t = 0.05; t < 4.0; t += 0.05) {
        clip.warpMarkers.insertMarker(WarpMarker{t, t});
    }

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    ASSERT_NEAR(static_cast<double>(result->numFrames()) / kSampleRate, 4.0, 0.05);

    constexpr double kWindowSeconds = 0.5;
    for (double windowStart = 0.0; windowStart + kWindowSeconds <= 4.0; windowStart += kWindowSeconds) {
        const auto start = static_cast<std::size_t>(windowStart * kSampleRate);
        const auto length = static_cast<std::size_t>(kWindowSeconds * kSampleRate);
        double sumSquares = 0.0;
        for (std::size_t i = start; i < start + length; ++i) {
            const double s = result->channels[0][i];
            sumSquares += s * s;
        }
        const double rms = std::sqrt(sumSquares / static_cast<double>(length));
        EXPECT_GT(rms, 0.3) << "silent (or near-silent) window at " << windowStart << "s";
    }
}

TEST(ClipRendererTest, LoopBakesCrossfadeUsingMaterialAfterTheLoopPoint) {

    constexpr std::size_t kRegionFrames = 2000;
    constexpr std::size_t kAfterLoopFrames = 600;
    constexpr double kRegionSeconds = static_cast<double>(kRegionFrames) / kSampleRate;

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    std::vector<float> channel(kRegionFrames + kAfterLoopFrames);
    std::fill(channel.begin(), channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames / 2), 0.0f);
    std::fill(channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames / 2),
              channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames), 1.0f);
    std::fill(channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames), channel.end(), 0.5f);
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.warpEnabled = false;
    clip.loopEnabled = true;
    clip.loopRegion = daw::core::looping::LoopRegion{0.0, kRegionSeconds, daw::core::looping::LoopSyncMode::FreeSync};

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), kRegionFrames);
    EXPECT_NEAR(result->channels[0][0], 0.5, 1e-4);
    EXPECT_NEAR(result->channels[0][511], 0.0, 1e-4);
    EXPECT_FLOAT_EQ(result->channels[0][512], 0.0f);
    EXPECT_FLOAT_EQ(result->channels[0][1999], 1.0f);
}

TEST(ClipRendererTest, DegenerateLoopRegionPreservesChannelCount) {

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    buffer->channels.assign(2, std::vector<float>(1000, 0.5f));

    AudioClip clip;
    clip.source = buffer;
    clip.warpEnabled = false;
    clip.loopEnabled = true;
    clip.loopRegion = daw::core::looping::LoopRegion{0.5, 0.1, daw::core::looping::LoopSyncMode::FreeSync};

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    EXPECT_EQ(result->numChannels(), 2u);
    EXPECT_EQ(result->numFrames(), 0u);
}

TEST(ClipRendererTest, EmptySourcePreservesChannelCountAndSampleRate) {

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = 96000.0;
    buffer->channels.resize(2);

    AudioClip clip;
    clip.source = buffer;
    clip.warpEnabled = false;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    EXPECT_EQ(result->numChannels(), 2u);
    EXPECT_EQ(result->numFrames(), 0u);
    EXPECT_DOUBLE_EQ(result->sampleRate, 96000.0);
}

TEST(ClipRendererTest, LoopPlaysWithHardCutWhenOnlyAFewFramesFollow) {

    constexpr std::size_t kRegionFrames = 2000;
    constexpr std::size_t kTinyAfterLoopFrames = 3;
    constexpr double kRegionSeconds = static_cast<double>(kRegionFrames) / kSampleRate;

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    std::vector<float> channel(kRegionFrames + kTinyAfterLoopFrames);
    std::fill(channel.begin(), channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames / 2), 0.0f);
    std::fill(channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames / 2),
              channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames), 1.0f);
    std::fill(channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames), channel.end(), 0.5f);
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.warpEnabled = false;
    clip.loopEnabled = true;
    clip.loopRegion = daw::core::looping::LoopRegion{0.0, kRegionSeconds, daw::core::looping::LoopSyncMode::FreeSync};

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), kRegionFrames);
    EXPECT_FLOAT_EQ(result->channels[0][0], 0.0f);
}

TEST(ClipRendererTest, LoopPlaysWithHardCutWhenNoMaterialFollowsAtAll) {

    constexpr std::size_t kRegionFrames = 2000;
    constexpr double kRegionSeconds = static_cast<double>(kRegionFrames) / kSampleRate;

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    std::vector<float> channel(kRegionFrames);
    std::fill(channel.begin(), channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames / 2), 0.0f);
    std::fill(channel.begin() + static_cast<std::ptrdiff_t>(kRegionFrames / 2), channel.end(), 1.0f);
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.warpEnabled = false;
    clip.loopEnabled = true;
    clip.loopRegion = daw::core::looping::LoopRegion{0.0, kRegionSeconds, daw::core::looping::LoopSyncMode::FreeSync};

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), kRegionFrames);
    EXPECT_FLOAT_EQ(result->channels[0][0], 0.0f);
    EXPECT_FLOAT_EQ(result->channels[0].back(), 1.0f);
}

TEST(ClipRendererTest, NoFadeIsANoOpReturningTheSameBufferIdentity) {

    AudioClip clip;
    clip.source = makeSineBuffer(440.0, 1.0);

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    EXPECT_EQ(result, clip.source);
}

TEST(ClipRendererTest, FadeInRampsFromSilenceToFullLevel) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    buffer->channels.assign(1, std::vector<float>(4410, 1.0f));

    AudioClip clip;
    clip.source = buffer;
    clip.fadeInSeconds = 0.05;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), 4410u);
    EXPECT_FLOAT_EQ(result->channels[0][0], 0.0f);
    EXPECT_NEAR(result->channels[0][1102], 0.5f, 0.01f);
    EXPECT_FLOAT_EQ(result->channels[0][2205], 1.0f);
    EXPECT_FLOAT_EQ(result->channels[0][4409], 1.0f);
}

TEST(ClipRendererTest, FadeOutRampsFromFullLevelToSilence) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    buffer->channels.assign(1, std::vector<float>(4410, 1.0f));

    AudioClip clip;
    clip.source = buffer;
    clip.fadeOutSeconds = 0.05;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), 4410u);
    EXPECT_FLOAT_EQ(result->channels[0][0], 1.0f);
    EXPECT_FLOAT_EQ(result->channels[0][2204], 1.0f);
    EXPECT_NEAR(result->channels[0][3307], 0.5f, 0.01f);
    EXPECT_NEAR(result->channels[0][4409], 0.0f, 0.01f);
}

TEST(ClipRendererTest, OverlappingFadeInAndFadeOutAreScaledToFitWithoutGoingNegative) {

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    buffer->channels.assign(1, std::vector<float>(1000, 1.0f));

    AudioClip clip;
    clip.source = buffer;
    clip.fadeInSeconds = 1000.0 / kSampleRate;
    clip.fadeOutSeconds = 1000.0 / kSampleRate;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), 1000u);
    for (float sample : result->channels[0]) {
        EXPECT_GE(sample, 0.0f);
        EXPECT_LE(sample, 1.0f);
    }
    EXPECT_FLOAT_EQ(result->channels[0][0], 0.0f);
}

TEST(ClipRendererTest, TrimSelectsSubRegionOfSourceWhenUnwarped) {

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    std::vector<float> channel;
    channel.insert(channel.end(), static_cast<std::size_t>(kSampleRate), 0.1f);
    channel.insert(channel.end(), static_cast<std::size_t>(kSampleRate), 0.5f);
    channel.insert(channel.end(), static_cast<std::size_t>(kSampleRate), 0.9f);
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.sourceOffsetSeconds = 1.0;
    clip.sourceLengthSeconds = 1.0;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), static_cast<std::size_t>(kSampleRate));
    EXPECT_FLOAT_EQ(result->channels[0][0], 0.5f);
    EXPECT_FLOAT_EQ(result->channels[0].back(), 0.5f);
}

TEST(ClipRendererTest, TrimWithNoLengthPlaysFromOffsetToSourceEnd) {
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    std::vector<float> channel;
    channel.insert(channel.end(), static_cast<std::size_t>(kSampleRate), 0.1f);
    channel.insert(channel.end(), static_cast<std::size_t>(0.5 * kSampleRate), 0.5f);
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.sourceOffsetSeconds = 1.0;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, nullptr);

    ASSERT_EQ(result->numFrames(), static_cast<std::size_t>(0.5 * kSampleRate));
    EXPECT_FLOAT_EQ(result->channels[0][0], 0.5f);
    EXPECT_FLOAT_EQ(result->channels[0].back(), 0.5f);
}

TEST(ClipRendererTest, WarpedTrimAppliesWarpMappingRelativeToTrimStartNotSourceStart) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 120.0, daw::core::tempo::TempoCurveType::Jump});

    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    constexpr double kTotalSeconds = 3.0;
    const auto totalFrames = static_cast<std::size_t>(kTotalSeconds * kSampleRate);
    const auto burstFrames = static_cast<std::size_t>(0.008 * kSampleRate);
    std::vector<float> channel(totalFrames, 0.0f);
    for (double t : {0.2, 1.5}) {
        const auto start = static_cast<std::size_t>(t * kSampleRate);
        for (std::size_t i = start; i < std::min(start + burstFrames, totalFrames); ++i) {
            channel[i] = 1.0f;
        }
    }
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.sourceOffsetSeconds = 1.0;
    clip.warpEnabled = true;

    clip.warpMarkers.moveMarker(1, WarpMarker{0.5, 1.0});

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    const double onset = findOnsetAfter(result->channels[0], 0.0, kSampleRate, 0.5f);
    ASSERT_GE(onset, 0.0) << "no transient found in the rendered output";
    EXPECT_NEAR(onset, 0.5, 0.005);
}

TEST(ClipRendererTest, PitchSemitonesShiftsFrequencyWhenWarped) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    AudioClip unshifted;
    unshifted.source = makeSineBuffer(440.0, 1.0);
    unshifted.warpEnabled = true;

    AudioClip shiftedUpOneOctave;
    shiftedUpOneOctave.source = makeSineBuffer(440.0, 1.0);
    shiftedUpOneOctave.warpEnabled = true;
    shiftedUpOneOctave.pitchSemitones = 12.0;

    SignalsmithTimeStretch unshiftedStretch;
    const auto unshiftedResult = prepareClipBuffer(unshifted, unshiftedStretch, &tempoMap);
    SignalsmithTimeStretch shiftedStretch;
    const auto shiftedResult = prepareClipBuffer(shiftedUpOneOctave, shiftedStretch, &tempoMap);

    const double unshiftedFrequency = dominantFrequency(unshiftedResult->channels[0], kSampleRate, 0.2, 0.5);
    const double shiftedFrequency = dominantFrequency(shiftedResult->channels[0], kSampleRate, 0.2, 0.5);
    ASSERT_GT(unshiftedFrequency, 0.0);
    ASSERT_GT(shiftedFrequency, 0.0);
    EXPECT_NEAR(shiftedFrequency / unshiftedFrequency, 2.0, 0.1);
}

TEST(ClipRendererTest, WarpedTrimTailNeverLeaksAudioFromPastTheTrimmedRegion) {

    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 60.0, daw::core::tempo::TempoCurveType::Jump});

    auto trimmedTone = makeSineBuffer(440.0, 1.0);
    auto forbiddenTail = makeSineBuffer(4000.0, 2.0);
    auto buffer = std::make_shared<AudioSampleBuffer>();
    buffer->sampleRate = kSampleRate;
    std::vector<float> channel = trimmedTone->channels[0];
    channel.insert(channel.end(), forbiddenTail->channels[0].begin(), forbiddenTail->channels[0].end());
    buffer->channels.push_back(std::move(channel));

    AudioClip clip;
    clip.source = buffer;
    clip.sourceLengthSeconds = 1.0;
    clip.warpEnabled = true;

    SignalsmithTimeStretch stretch;
    const auto result = prepareClipBuffer(clip, stretch, &tempoMap);

    ASSERT_NEAR(static_cast<double>(result->numFrames()) / kSampleRate, 1.0, 0.05);
    const double tailFrequency =
        dominantFrequency(result->channels[0], kSampleRate, static_cast<double>(result->numFrames()) / kSampleRate - 0.15, 0.1);
    EXPECT_NEAR(tailFrequency, 440.0, 30.0) << "tail reads closer to the forbidden 4000Hz region than to the trimmed 440Hz tone";
}

}
}
