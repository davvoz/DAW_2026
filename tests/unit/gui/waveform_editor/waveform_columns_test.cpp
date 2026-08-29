#include "gui/waveform_editor/waveform_columns.hpp"

#include <vector>

#include <gtest/gtest.h>

#include "core/clip/audio_sample_buffer.hpp"

namespace daw::gui::waveform_editor {
namespace {

TEST(WaveformColumnsTest, NonPositivePixelWidthReturnsEmpty) {
    const std::vector<float> samples{1.0f, 2.0f, 3.0f};
    EXPECT_TRUE(computeWaveformColumns(samples, 0).empty());
    EXPECT_TRUE(computeWaveformColumns(samples, -5).empty());
}

TEST(WaveformColumnsTest, EmptySamplesProducesColumnsWithoutSamples) {
    const auto columns = computeWaveformColumns(std::span<const float>{}, 4);
    ASSERT_EQ(columns.size(), 4u);
    for (const auto& column : columns) {
        EXPECT_FALSE(column.hasSamples);
    }
}

TEST(WaveformColumnsTest, SplitsSamplesIntoExactMinMaxColumns) {
    // 10 frames, 2 columns: column 0 = frames [0,5) -> {0..4}, column 1 = frames [5,10) -> {5..9}.
    const std::vector<float> samples{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    const auto columns = computeWaveformColumns(samples, 2);
    ASSERT_EQ(columns.size(), 2u);
    EXPECT_TRUE(columns[0].hasSamples);
    EXPECT_FLOAT_EQ(columns[0].minSample, 0.0f);
    EXPECT_FLOAT_EQ(columns[0].maxSample, 4.0f);
    EXPECT_TRUE(columns[1].hasSamples);
    EXPECT_FLOAT_EQ(columns[1].minSample, 5.0f);
    EXPECT_FLOAT_EQ(columns[1].maxSample, 9.0f);
}

TEST(WaveformColumnsTest, ColumnsThatMapToNoFrameAreMarkedWithoutSamples) {
    // 2 frames spread over 5 pixel columns: some columns get no frame at all.
    const std::vector<float> samples{10.0f, 20.0f};
    const auto columns = computeWaveformColumns(samples, 5);
    ASSERT_EQ(columns.size(), 5u);
    EXPECT_FALSE(columns[0].hasSamples);
    EXPECT_FALSE(columns[1].hasSamples);
    ASSERT_TRUE(columns[2].hasSamples);
    EXPECT_FLOAT_EQ(columns[2].minSample, 10.0f);
    EXPECT_FLOAT_EQ(columns[2].maxSample, 10.0f);
    EXPECT_FALSE(columns[3].hasSamples);
    ASSERT_TRUE(columns[4].hasSamples);
    EXPECT_FLOAT_EQ(columns[4].minSample, 20.0f);
    EXPECT_FLOAT_EQ(columns[4].maxSample, 20.0f);
}

TEST(ComputeWarpEditorBeatRangeTest, RangeDependsOnlyOnDurationAndBpmNeverOnMarkers) {
    // Regression test for the feedback-loop bug this function's own doc
    // comment describes: an earlier version derived the beat range from the
    // *current* warp mapping, which for a two-marker clip made a dragged
    // marker's own on-screen fraction mathematically invariant (the ruler
    // rescaled by the same factor as the drag). This function's signature
    // doesn't even accept markers, which is the actual guarantee; this test
    // just pins the concrete formula.
    const auto range = computeWarpEditorBeatRange(/*sourceDurationSeconds=*/2.0, /*bpm=*/120.0);
    EXPECT_DOUBLE_EQ(range.minBeat, 0.0);
    EXPECT_DOUBLE_EQ(range.totalBeats, 4.0);  // 2s * 120 BPM / 60 = 4 beats
}

TEST(ComputeWarpEditorBeatRangeTest, NonPositiveInputsProduceAnEmptyRange) {
    EXPECT_DOUBLE_EQ(computeWarpEditorBeatRange(0.0, 120.0).totalBeats, 0.0);
    EXPECT_DOUBLE_EQ(computeWarpEditorBeatRange(2.0, 0.0).totalBeats, 0.0);
    EXPECT_DOUBLE_EQ(computeWarpEditorBeatRange(-1.0, 120.0).totalBeats, 0.0);
}

TEST(WarpMappingTest, IdentityMappingRoundTrips) {
    // (0s, beat0), (1s, beat1): identity, same as WarpMarkerTrack's own
    // default.
    const std::vector<EditableWarpMarker> markers{{0.0, 0.0}, {1.0, 1.0}};
    EXPECT_DOUBLE_EQ(warpAudioTimeToBeat(markers, 0.5), 0.5);
    EXPECT_DOUBLE_EQ(warpBeatToAudioTime(markers, 0.5), 0.5);
}

TEST(WarpMappingTest, ExtrapolatesPastEitherEndUsingItsOwnSegmentSlope) {
    const std::vector<EditableWarpMarker> markers{{0.0, 0.0}, {1.0, 1.0}};
    EXPECT_DOUBLE_EQ(warpAudioTimeToBeat(markers, 2.0), 2.0);
    EXPECT_DOUBLE_EQ(warpAudioTimeToBeat(markers, -1.0), -1.0);
    EXPECT_DOUBLE_EQ(warpBeatToAudioTime(markers, 2.0), 2.0);
    EXPECT_DOUBLE_EQ(warpBeatToAudioTime(markers, -1.0), -1.0);
}

TEST(WarpMappingTest, PiecewiseLinearAcrossMultipleSegments) {
    // (0,0) (1,1) (2,4): second segment compresses 1s of audio into 3 beats.
    const std::vector<EditableWarpMarker> markers{{0.0, 0.0}, {1.0, 1.0}, {2.0, 4.0}};
    EXPECT_DOUBLE_EQ(warpAudioTimeToBeat(markers, 1.5), 2.5);
    EXPECT_DOUBLE_EQ(warpBeatToAudioTime(markers, 2.5), 1.5);
}

TEST(ComputeWarpedWaveformColumnsTest, NonPositivePixelWidthReturnsEmpty) {
    daw::core::clip::AudioSampleBuffer buffer;
    buffer.channels.push_back(std::vector<float>(10, 1.0f));
    const std::vector<EditableWarpMarker> markers{{0.0, 0.0}, {1.0, 1.0}};
    EXPECT_TRUE(computeWarpedWaveformColumns(buffer, markers, 0.0, 1.0, 0).empty());
}

TEST(ComputeWarpedWaveformColumnsTest, EmptyBufferProducesColumnsWithoutSamples) {
    daw::core::clip::AudioSampleBuffer buffer;
    buffer.channels.push_back({});
    const std::vector<EditableWarpMarker> markers{{0.0, 0.0}, {1.0, 1.0}};
    const auto columns = computeWarpedWaveformColumns(buffer, markers, 0.0, 1.0, 4);
    ASSERT_EQ(columns.size(), 4u);
    for (const auto& column : columns) {
        EXPECT_FALSE(column.hasSamples);
    }
}

TEST(ComputeWarpedWaveformColumnsTest, CompressedSegmentPacksMoreSourceContentIntoFewerColumns) {
    // 10 frames @ 1Hz sample rate (so frame index == audio-time seconds),
    // identity mapping (0,0)-(10,10) i.e. 1 beat == 1 frame == 1 second:
    // each of 10 equal-width columns should see exactly one frame.
    daw::core::clip::AudioSampleBuffer buffer;
    buffer.sampleRate = 1.0;
    buffer.channels.push_back({0, 1, 2, 3, 4, 5, 6, 7, 8, 9});
    const std::vector<EditableWarpMarker> identity{{0.0, 0.0}, {10.0, 10.0}};
    const auto identityColumns = computeWarpedWaveformColumns(buffer, identity, 0.0, 10.0, 10);
    ASSERT_EQ(identityColumns.size(), 10u);
    for (std::size_t i = 0; i < identityColumns.size(); ++i) {
        ASSERT_TRUE(identityColumns[i].hasSamples) << "column " << i;
        EXPECT_FLOAT_EQ(identityColumns[i].minSample, static_cast<float>(i));
    }

    // Same buffer, but the second half of the source (frames [5,10), i.e.
    // audio-time [5s,10s)) is compressed into just beats [5,6) instead of
    // [5,10) — a genuine 5x local compression. The single warped column
    // covering that beat range must see every one of those 5 frames.
    const std::vector<EditableWarpMarker> compressed{{0.0, 0.0}, {5.0, 5.0}, {10.0, 6.0}};
    const auto compressedColumns = computeWarpedWaveformColumns(buffer, compressed, 0.0, 6.0, 6);
    ASSERT_EQ(compressedColumns.size(), 6u);
    for (std::size_t i = 0; i < 5; ++i) {
        ASSERT_TRUE(compressedColumns[i].hasSamples) << "column " << i;
        EXPECT_FLOAT_EQ(compressedColumns[i].minSample, static_cast<float>(i));
    }
    ASSERT_TRUE(compressedColumns[5].hasSamples);
    EXPECT_FLOAT_EQ(compressedColumns[5].minSample, 5.0f);
    EXPECT_FLOAT_EQ(compressedColumns[5].maxSample, 9.0f);  // all 5 compressed frames land in this one column
}

}  // namespace
}  // namespace daw::gui::waveform_editor
