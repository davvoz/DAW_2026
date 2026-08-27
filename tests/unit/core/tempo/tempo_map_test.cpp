#include "core/tempo/tempo_map.hpp"

#include <cmath>

#include <gtest/gtest.h>

namespace daw::core::tempo {
namespace {

TEST(TempoMapTest, DefaultIsConstant120Bpm) {
    const TempoMap map;
    EXPECT_NEAR(map.beatToSeconds(0.0), 0.0, 1e-9);
    EXPECT_NEAR(map.beatToSeconds(2.0), 1.0, 1e-9);  // 2 beats at 120 BPM = 1 second
    EXPECT_NEAR(map.secondsToBeat(1.0), 2.0, 1e-9);
}

TEST(TempoMapTest, ConstantTempoRoundTrips) {
    TempoMap map;
    for (double beat = -3.0; beat <= 17.0; beat += 0.37) {
        const double seconds = map.beatToSeconds(beat);
        EXPECT_NEAR(map.secondsToBeat(seconds), beat, 1e-6);
    }
}

TEST(TempoMapTest, JumpCurveIsADiscontinuousStep) {
    TempoMap map;
    map.movePoint(0, TempoPoint{0.0, 120.0, TempoCurveType::Jump});
    map.insertPoint(TempoPoint{4.0, 60.0, TempoCurveType::Jump});

    // First 4 beats at 120 BPM: 2 seconds.
    EXPECT_NEAR(map.beatToSeconds(4.0), 2.0, 1e-9);
    // Next 4 beats at 60 BPM: 4 more seconds.
    EXPECT_NEAR(map.beatToSeconds(8.0), 6.0, 1e-9);
    EXPECT_NEAR(map.secondsToBeat(6.0), 8.0, 1e-6);
}

TEST(TempoMapTest, RampCurveMatchesClosedFormIntegral) {
    TempoMap map;
    map.movePoint(0, TempoPoint{0.0, 120.0, TempoCurveType::Ramp});
    map.insertPoint(TempoPoint{4.0, 240.0, TempoCurveType::Jump});

    // slope = (240-120)/4 = 30 bpm/beat. seconds = (60/30) * ln(240/120) = 2*ln(2).
    const double expected = 2.0 * std::log(2.0);
    EXPECT_NEAR(map.beatToSeconds(4.0), expected, 1e-9);
}

TEST(TempoMapTest, RampCurveRoundTripsInsideSegment) {
    TempoMap map;
    map.movePoint(0, TempoPoint{0.0, 120.0, TempoCurveType::Ramp});
    map.insertPoint(TempoPoint{8.0, 90.0, TempoCurveType::Jump});

    for (double beat = 0.0; beat <= 8.0; beat += 0.53) {
        const double seconds = map.beatToSeconds(beat);
        EXPECT_NEAR(map.secondsToBeat(seconds), beat, 1e-6);
    }
}

TEST(TempoMapTest, ExtrapolatesAtConstantBpmBeforeFirstAndAfterLastPoint) {
    TempoMap map;
    map.movePoint(0, TempoPoint{4.0, 120.0, TempoCurveType::Jump});
    map.insertPoint(TempoPoint{8.0, 60.0, TempoCurveType::Jump});

    // Before the first point (beat 4): still constant at 120 BPM, anchored so beat 0 = second 0.
    EXPECT_NEAR(map.beatToSeconds(0.0), 0.0, 1e-9);
    EXPECT_NEAR(map.beatToSeconds(4.0), 2.0, 1e-9);

    // After the last point (beat 8): constant at 60 BPM.
    const double secondsAt8 = map.beatToSeconds(8.0);
    EXPECT_NEAR(map.beatToSeconds(10.0), secondsAt8 + 2.0, 1e-9);
}

TEST(TempoMapTest, BpmAtBeatIsConstantAcrossAJumpSegment) {
    TempoMap map;
    map.movePoint(0, TempoPoint{0.0, 120.0, TempoCurveType::Jump});
    map.insertPoint(TempoPoint{4.0, 60.0, TempoCurveType::Jump});

    EXPECT_NEAR(map.bpmAtBeat(0.0), 120.0, 1e-9);
    EXPECT_NEAR(map.bpmAtBeat(3.9), 120.0, 1e-9);
    EXPECT_NEAR(map.bpmAtBeat(4.0), 60.0, 1e-9);
    EXPECT_NEAR(map.bpmAtBeat(10.0), 60.0, 1e-9);  // extrapolates past the last point
}

TEST(TempoMapTest, BpmAtBeatInterpolatesLinearlyAcrossARampSegment) {
    TempoMap map;
    map.movePoint(0, TempoPoint{0.0, 120.0, TempoCurveType::Ramp});
    map.insertPoint(TempoPoint{4.0, 240.0, TempoCurveType::Jump});

    EXPECT_NEAR(map.bpmAtBeat(0.0), 120.0, 1e-9);
    EXPECT_NEAR(map.bpmAtBeat(2.0), 180.0, 1e-9);  // halfway: linear in beat, per Fase 7 decisione 2
    EXPECT_NEAR(map.bpmAtBeat(4.0), 240.0, 1e-9);
}

TEST(TempoMapTest, RemovePointRefusesToGoBelowOnePoint) {
    TempoMap map;
    map.removePoint(0);
    EXPECT_EQ(map.numPoints(), 1u);
}

TEST(TempoMapTest, InsertPointKeepsPointsSortedByBeat) {
    TempoMap map;
    map.movePoint(0, TempoPoint{0.0, 100.0, TempoCurveType::Jump});
    map.insertPoint(TempoPoint{2.0, 140.0, TempoCurveType::Jump});
    map.insertPoint(TempoPoint{1.0, 120.0, TempoCurveType::Jump});

    ASSERT_EQ(map.numPoints(), 3u);
    EXPECT_NEAR(map.point(0).beatPosition, 0.0, 1e-9);
    EXPECT_NEAR(map.point(1).beatPosition, 1.0, 1e-9);
    EXPECT_NEAR(map.point(2).beatPosition, 2.0, 1e-9);
}

}  // namespace
}  // namespace daw::core::tempo
