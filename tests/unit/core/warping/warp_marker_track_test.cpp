#include "core/warping/warp_marker_track.hpp"

#include <gtest/gtest.h>

namespace daw::core::warping {
namespace {

TEST(WarpMarkerTrackTest, DefaultConstructionGivesIdentityMappingAtOneBeatPerSecond) {
    WarpMarkerTrack track;
    EXPECT_EQ(track.numMarkers(), 2u);
    EXPECT_DOUBLE_EQ(track.audioTimeToBeat(0.5), 0.5);
    EXPECT_DOUBLE_EQ(track.beatToAudioTime(0.5), 0.5);
}

TEST(WarpMarkerTrackTest, InsertKeepsMarkersSortedByAudioTime) {
    WarpMarkerTrack track;
    track.insertMarker(WarpMarker{0.5, 2.0});
    ASSERT_EQ(track.numMarkers(), 3u);
    EXPECT_DOUBLE_EQ(track.marker(0).audioTimeSeconds, 0.0);
    EXPECT_DOUBLE_EQ(track.marker(1).audioTimeSeconds, 0.5);
    EXPECT_DOUBLE_EQ(track.marker(2).audioTimeSeconds, 1.0);
}

TEST(WarpMarkerTrackTest, InsertReturnsTheInsertedMarkersIndex) {
    WarpMarkerTrack track;
    const auto index = track.insertMarker(WarpMarker{0.5, 2.0});
    EXPECT_EQ(track.marker(index).audioTimeSeconds, 0.5);
}

TEST(WarpMarkerTrackTest, RemoveMarkerDeletesIt) {
    WarpMarkerTrack track;
    const auto index = track.insertMarker(WarpMarker{0.5, 0.5});
    ASSERT_EQ(track.numMarkers(), 3u);
    track.removeMarker(index);
    EXPECT_EQ(track.numMarkers(), 2u);
}

TEST(WarpMarkerTrackTest, RemoveMarkerRefusesToGoBelowTwoMarkers) {
    WarpMarkerTrack track;
    track.removeMarker(0);
    track.removeMarker(0);
    EXPECT_EQ(track.numMarkers(), 2u);  // unchanged: floor enforced
}

TEST(WarpMarkerTrackTest, RemoveMarkerIgnoresOutOfRangeIndex) {
    WarpMarkerTrack track;
    track.removeMarker(999);
    EXPECT_EQ(track.numMarkers(), 2u);
}

TEST(WarpMarkerTrackTest, MoveMarkerUpdatesPositionAndReSorts) {
    WarpMarkerTrack track;
    const auto index = track.insertMarker(WarpMarker{0.3, 0.3});
    track.moveMarker(index, WarpMarker{0.8, 0.8});

    bool found = false;
    for (std::size_t i = 0; i < track.numMarkers(); ++i) {
        if (track.marker(i).audioTimeSeconds == 0.8) {
            found = true;
        }
    }
    EXPECT_TRUE(found);
    // still sorted
    for (std::size_t i = 0; i + 1 < track.numMarkers(); ++i) {
        EXPECT_LE(track.marker(i).audioTimeSeconds, track.marker(i + 1).audioTimeSeconds);
    }
}

TEST(WarpMarkerTrackTest, PiecewiseLinearInterpolationBetweenMarkers) {
    WarpMarkerTrack track;
    track.insertMarker(WarpMarker{2.0, 4.0});  // markers now: (0,0) (1,1) (2,4)
    EXPECT_DOUBLE_EQ(track.audioTimeToBeat(1.5), 2.5);
}

TEST(WarpMarkerTrackTest, ExtrapolatesBeyondLastMarkerUsingLastSegmentSlope) {
    WarpMarkerTrack track;  // (0,0)-(1,1), slope 1
    EXPECT_DOUBLE_EQ(track.audioTimeToBeat(2.0), 2.0);
    EXPECT_DOUBLE_EQ(track.beatToAudioTime(2.0), 2.0);
}

TEST(WarpMarkerTrackTest, ExtrapolatesBeforeTheFirstMarker) {
    WarpMarkerTrack track;
    EXPECT_DOUBLE_EQ(track.audioTimeToBeat(-1.0), -1.0);
    EXPECT_DOUBLE_EQ(track.beatToAudioTime(-1.0), -1.0);
}

TEST(WarpMarkerTrackTest, RoundTripsThroughBothDirections) {
    WarpMarkerTrack track;
    track.insertMarker(WarpMarker{2.0, 3.5});
    for (double audioTime : {0.0, 0.25, 0.9, 1.4, 2.0}) {
        const double beat = track.audioTimeToBeat(audioTime);
        EXPECT_NEAR(track.beatToAudioTime(beat), audioTime, 1e-9);
    }
}

TEST(WarpMarkerTrackTest, SnapToGridRoundsToNearestGridLine) {
    EXPECT_DOUBLE_EQ(WarpMarkerTrack::snapToGrid(1.1, 0.25), 1.0);
    EXPECT_DOUBLE_EQ(WarpMarkerTrack::snapToGrid(1.2, 0.25), 1.25);
    EXPECT_DOUBLE_EQ(WarpMarkerTrack::snapToGrid(1.0, 0.0), 1.0);  // non-positive grid: no-op
}

TEST(WarpMarkerTrackTest, DefaultStretchModeIsComplex) {
    WarpMarkerTrack track;
    EXPECT_EQ(track.stretchMode, WarpMode::Complex);
}

TEST(WarpMarkerTrackTest, SetMarkersReplacesTheWholeListAndSorts) {
    WarpMarkerTrack track;
    track.setMarkers({WarpMarker{2.0, 2.0}, WarpMarker{0.0, 0.0}, WarpMarker{1.0, 1.0}});

    ASSERT_EQ(track.numMarkers(), 3u);
    EXPECT_DOUBLE_EQ(track.marker(0).audioTimeSeconds, 0.0);
    EXPECT_DOUBLE_EQ(track.marker(1).audioTimeSeconds, 1.0);
    EXPECT_DOUBLE_EQ(track.marker(2).audioTimeSeconds, 2.0);
}

TEST(WarpMarkerTrackTest, SetMarkersDoesNotCorruptDataWhenInputCrossesOrderLikeADragWould) {
    // Regression test for the bug this method replaced: committing an
    // editable, index-addressed marker list via per-index moveMarker()
    // calls corrupted data as soon as two markers crossed order (e.g. the
    // marker at index 0 dragged past the one at index 1) because
    // moveMarker()'s own re-sort shifted what a later index referred to.
    // setMarkers() takes the whole list at once, so no such shift can
    // happen: every input marker's own (time, beat) pair must survive
    // intact, whatever order they arrive in.
    WarpMarkerTrack track;
    // Marker originally "at index 0" dragged past the one "at index 1":
    // input order no longer matches audio-time order.
    track.setMarkers({WarpMarker{0.9, 0.9}, WarpMarker{0.2, 0.2}});

    ASSERT_EQ(track.numMarkers(), 2u);
    EXPECT_DOUBLE_EQ(track.marker(0).audioTimeSeconds, 0.2);
    EXPECT_DOUBLE_EQ(track.marker(0).beatPosition, 0.2);
    EXPECT_DOUBLE_EQ(track.marker(1).audioTimeSeconds, 0.9);
    EXPECT_DOUBLE_EQ(track.marker(1).beatPosition, 0.9);
}

TEST(WarpMarkerTrackTest, SetMarkersWithFewerThanTwoMarkersIsANoOp) {
    WarpMarkerTrack track;
    track.insertMarker(WarpMarker{0.5, 0.5});
    ASSERT_EQ(track.numMarkers(), 3u);

    track.setMarkers({WarpMarker{0.7, 0.7}});
    EXPECT_EQ(track.numMarkers(), 3u);  // unchanged: below the 2-marker floor
}

TEST(WarpMarkerTrackTest, SetMarkersDoesNotResetStretchMode) {
    WarpMarkerTrack track;
    track.stretchMode = WarpMode::Beats;

    track.setMarkers({WarpMarker{0.0, 0.0}, WarpMarker{1.0, 1.0}});

    EXPECT_EQ(track.stretchMode, WarpMode::Beats);
}

}  // namespace
}  // namespace daw::core::warping
