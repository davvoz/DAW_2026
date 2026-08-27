#include "gui/pianoroll/piano_roll_grid.hpp"

#include <gtest/gtest.h>

namespace daw::gui::pianoroll {
namespace {

// Round numbers throughout (canvas 800x720, 8 visible beats, 36 rows of
// exactly 20px) so round-trip assertions can use tight tolerances without
// fighting incidental floating-point noise.
constexpr float kCanvasX = 100.0f;
constexpr float kCanvasY = 50.0f;
constexpr float kCanvasWidth = 800.0f;
constexpr float kCanvasHeight = 720.0f;

PianoRollGridSettings makeSettings() {
    PianoRollGridSettings settings;
    settings.gridResolutionBeats = 0.25;
    settings.visibleBeats = 8.0;
    settings.lowestPitch = 48;
    settings.highestPitch = 83;  // 36 rows
    return settings;
}

TEST(PianoRollGridTest, BeatToXMapsTheStartAndEndOfTheVisibleRange) {
    const auto settings = makeSettings();
    EXPECT_FLOAT_EQ(beatToX(0.0, kCanvasX, kCanvasWidth, settings), kCanvasX);
    EXPECT_FLOAT_EQ(beatToX(8.0, kCanvasX, kCanvasWidth, settings), kCanvasX + kCanvasWidth);
    EXPECT_FLOAT_EQ(beatToX(4.0, kCanvasX, kCanvasWidth, settings), kCanvasX + kCanvasWidth * 0.5f);
}

TEST(PianoRollGridTest, XToBeatIsTheExactInverseOfBeatToX) {
    const auto settings = makeSettings();
    for (double beat : {0.0, 1.5, 4.0, 7.75, 8.0}) {
        const float x = beatToX(beat, kCanvasX, kCanvasWidth, settings);
        EXPECT_NEAR(xToBeat(x, kCanvasX, kCanvasWidth, settings), beat, 1e-4);
    }
}

TEST(PianoRollGridTest, PitchToYPlacesTheHighestPitchAtTheTopRow) {
    const auto settings = makeSettings();
    EXPECT_FLOAT_EQ(pitchToY(settings.highestPitch, kCanvasY, kCanvasHeight, settings), kCanvasY);
    // 36 rows of 20px each -> lowest pitch is the 36th (index 35) row: canvasY + 35*20.
    EXPECT_FLOAT_EQ(pitchToY(settings.lowestPitch, kCanvasY, kCanvasHeight, settings), kCanvasY + 700.0f);
}

TEST(PianoRollGridTest, YToPitchIsTheExactInverseOfPitchToY) {
    const auto settings = makeSettings();
    for (std::uint8_t pitch = settings.lowestPitch; pitch <= settings.highestPitch; ++pitch) {
        const float y = pitchToY(pitch, kCanvasY, kCanvasHeight, settings);
        EXPECT_EQ(yToPitch(y, kCanvasY, kCanvasHeight, settings), pitch) << "pitch " << static_cast<int>(pitch);
    }
}

TEST(PianoRollGridTest, YToPitchClampsOutOfRangeCoordinates) {
    const auto settings = makeSettings();
    EXPECT_EQ(yToPitch(kCanvasY - 1000.0f, kCanvasY, kCanvasHeight, settings), settings.highestPitch);
    EXPECT_EQ(yToPitch(kCanvasY + 1000.0f, kCanvasY, kCanvasHeight, settings), settings.lowestPitch);
}

TEST(PianoRollGridTest, SnapBeatToGridRoundsToTheNearestGridLine) {
    EXPECT_NEAR(snapBeatToGrid(1.1, 0.25), 1.0, 1e-9);
    EXPECT_NEAR(snapBeatToGrid(1.2, 0.25), 1.25, 1e-9);
}

TEST(PianoRollGridTest, MidiNoteNameUsesScientificPitchNotation) {
    EXPECT_EQ(midiNoteName(60), "C4");
    EXPECT_EQ(midiNoteName(61), "C#4");
    EXPECT_EQ(midiNoteName(69), "A4");
    EXPECT_EQ(midiNoteName(72), "C5");
    EXPECT_EQ(midiNoteName(48), "C3");
}

}  // namespace
}  // namespace daw::gui::pianoroll
