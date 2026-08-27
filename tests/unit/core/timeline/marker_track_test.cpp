#include "core/timeline/marker_track.hpp"

#include <gtest/gtest.h>

namespace daw::core::timeline {
namespace {

TEST(MarkerTrackTest, StartsEmpty) {
    const MarkerTrack track;
    EXPECT_EQ(track.numMarkers(), 0u);
}

TEST(MarkerTrackTest, InsertKeepsMarkersSortedByBeatPosition) {
    MarkerTrack track;
    track.insertMarker(MusicalMarker{8.0, "Chorus"});
    track.insertMarker(MusicalMarker{0.0, "Intro"});
    track.insertMarker(MusicalMarker{4.0, "Verse"});

    ASSERT_EQ(track.numMarkers(), 3u);
    EXPECT_EQ(track.marker(0).name, "Intro");
    EXPECT_EQ(track.marker(1).name, "Verse");
    EXPECT_EQ(track.marker(2).name, "Chorus");
}

TEST(MarkerTrackTest, InsertReturnsTheResultingIndex) {
    MarkerTrack track;
    track.insertMarker(MusicalMarker{8.0, "Chorus"});
    const std::size_t index = track.insertMarker(MusicalMarker{4.0, "Verse"});
    EXPECT_EQ(index, 0u);
    EXPECT_EQ(track.marker(index).name, "Verse");
}

TEST(MarkerTrackTest, RemoveMarkerDeletesIt) {
    MarkerTrack track;
    track.insertMarker(MusicalMarker{0.0, "Intro"});
    track.insertMarker(MusicalMarker{4.0, "Verse"});
    track.removeMarker(0);

    ASSERT_EQ(track.numMarkers(), 1u);
    EXPECT_EQ(track.marker(0).name, "Verse");
}

TEST(MarkerTrackTest, RemoveMarkerOutOfRangeIsNoOp) {
    MarkerTrack track;
    track.insertMarker(MusicalMarker{0.0, "Intro"});
    track.removeMarker(5);
    EXPECT_EQ(track.numMarkers(), 1u);
}

TEST(MarkerTrackTest, MoveMarkerReSortsWhenOrderChanges) {
    MarkerTrack track;
    track.insertMarker(MusicalMarker{0.0, "Intro"});
    track.insertMarker(MusicalMarker{4.0, "Verse"});
    track.moveMarker(0, 10.0);  // move "Intro" past "Verse"

    ASSERT_EQ(track.numMarkers(), 2u);
    EXPECT_EQ(track.marker(0).name, "Verse");
    EXPECT_EQ(track.marker(1).name, "Intro");
    EXPECT_DOUBLE_EQ(track.marker(1).beatPosition, 10.0);
}

}  // namespace
}  // namespace daw::core::timeline
