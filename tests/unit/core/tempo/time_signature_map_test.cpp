#include "core/tempo/time_signature_map.hpp"

#include <gtest/gtest.h>

namespace daw::core::tempo {
namespace {

TEST(TimeSignatureMapTest, DefaultIsFourFour) {
    const TimeSignatureMap map;
    const MusicalPosition pos = map.beatToMusicalPosition(5.0);
    EXPECT_EQ(pos.bar, 1);
    EXPECT_EQ(pos.beatInBar, 1u);
    EXPECT_EQ(pos.tick, 0u);
}

TEST(TimeSignatureMapTest, RoundTripsThroughoutSeveralBarsAtDefaultSignature) {
    const TimeSignatureMap map;
    for (double beat = 0.0; beat < 20.0; beat += 0.25) {
        const MusicalPosition pos = map.beatToMusicalPosition(beat);
        EXPECT_NEAR(map.musicalPositionToBeat(pos), beat, 1e-6);
    }
}

TEST(TimeSignatureMapTest, FirstBeatOfEachBarIsDetectedAsDownbeat) {
    const TimeSignatureMap map;
    for (std::int64_t bar = 0; bar < 5; ++bar) {
        const double beat = static_cast<double>(bar) * 4.0;
        const MusicalPosition pos = map.beatToMusicalPosition(beat);
        EXPECT_EQ(pos.bar, bar);
        EXPECT_EQ(pos.beatInBar, 0u);
    }
}

TEST(TimeSignatureMapTest, SignatureChangeShiftsBeatsPerBarFromThatBarOnward) {
    TimeSignatureMap map;
    map.insertPoint(TimeSignaturePoint{4, 3, 4});

    const MusicalPosition atBar4 = map.beatToMusicalPosition(16.0);
    EXPECT_EQ(atBar4.bar, 4);
    EXPECT_EQ(atBar4.beatInBar, 0u);

    const MusicalPosition atBar5 = map.beatToMusicalPosition(19.0);
    EXPECT_EQ(atBar5.bar, 5);
    EXPECT_EQ(atBar5.beatInBar, 0u);
}

TEST(TimeSignatureMapTest, RoundTripsAcrossASignatureChange) {
    TimeSignatureMap map;
    map.insertPoint(TimeSignaturePoint{4, 3, 4});

    for (double beat = 0.0; beat < 30.0; beat += 0.5) {
        const MusicalPosition pos = map.beatToMusicalPosition(beat);
        EXPECT_NEAR(map.musicalPositionToBeat(pos), beat, 1e-6);
    }
}

TEST(TimeSignatureMapTest, MovePointChangesTheInitialSignatureInPlace) {
    TimeSignatureMap map;
    map.movePoint(0, TimeSignaturePoint{0, 3, 4});

    EXPECT_EQ(map.numPoints(), 1u);
    const MusicalPosition atBar2 = map.beatToMusicalPosition(6.0);
    EXPECT_EQ(atBar2.bar, 2);
    EXPECT_EQ(atBar2.beatInBar, 0u);
}

TEST(TimeSignatureMapTest, MovePointOutOfRangeIsANoOp) {
    TimeSignatureMap map;
    map.movePoint(5, TimeSignaturePoint{0, 3, 4});
    EXPECT_EQ(map.point(0).numerator, 4u);
    EXPECT_EQ(map.point(0).denominator, 4u);
}

TEST(TimeSignatureMapTest, TickRoundingNeverReachesTicksPerBeat) {
    const TimeSignatureMap map;

    const MusicalPosition pos = map.beatToMusicalPosition(4.0 - 1e-13);
    EXPECT_LT(pos.tick, kTicksPerBeat);
    EXPECT_EQ(pos.bar, 1);
    EXPECT_EQ(pos.beatInBar, 0u);
    EXPECT_EQ(pos.tick, 0u);
}

TEST(TimeSignatureMapTest, SignatureAtBeatIsConstantWithinASegment) {
    const TimeSignatureMap map;
    EXPECT_EQ(map.signatureAtBeat(0.0).numerator, 4u);
    EXPECT_EQ(map.signatureAtBeat(3.5).numerator, 4u);
    EXPECT_EQ(map.signatureAtBeat(100.0).denominator, 4u);
}

TEST(TimeSignatureMapTest, SignatureAtBeatChangesExactlyAtTheSignatureChangeBar) {
    TimeSignatureMap map;
    map.insertPoint(TimeSignaturePoint{4, 3, 4});

    const TimeSignaturePoint justBefore = map.signatureAtBeat(15.999);
    EXPECT_EQ(justBefore.numerator, 4u);

    const TimeSignaturePoint atChange = map.signatureAtBeat(16.0);
    EXPECT_EQ(atChange.numerator, 3u);
    EXPECT_EQ(atChange.denominator, 4u);
}

TEST(TimeSignatureMapTest, RemovePointRefusesToGoBelowOnePoint) {
    TimeSignatureMap map;
    map.removePoint(0);
    EXPECT_EQ(map.numPoints(), 1u);
}

}
}
