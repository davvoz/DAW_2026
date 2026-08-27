#include "gui/waveform_editor/waveform_columns.hpp"

#include <vector>

#include <gtest/gtest.h>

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

}  // namespace
}  // namespace daw::gui::waveform_editor
