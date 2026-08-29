#include "core/looping/elastic_loop.hpp"

#include <gtest/gtest.h>

namespace daw::core::looping {
namespace {

using daw::core::warping::WarpMarker;
using daw::core::warping::WarpMarkerTrack;

TEST(ElasticLoopTest, IdentityMappingProducesRatioMatchingNaturalDuration) {
    WarpMarkerTrack track;
    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 0.0, 4.0, 4.0), 1.0);
    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 0.0, 4.0, 2.0), 0.5);
    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 0.0, 4.0, 8.0), 2.0);
}

TEST(ElasticLoopTest, NonIdentityMappingUsesTheMarkerTrackInterpolation) {
    WarpMarkerTrack track;
    track.insertMarker(WarpMarker{2.0, 4.0});

    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 1.0, 4.0, 0.5), 0.5);
}

TEST(ElasticLoopTest, NonPositiveTargetDurationReturnsIdentityRatio) {
    WarpMarkerTrack track;
    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 0.0, 4.0, 0.0), 1.0);
    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 0.0, 4.0, -1.0), 1.0);
}

TEST(ElasticLoopTest, ZeroLengthBeatRegionReturnsIdentityRatio) {
    WarpMarkerTrack track;
    EXPECT_DOUBLE_EQ(computeElasticLoopStretchRatio(track, 2.0, 2.0, 3.0), 1.0);
}

}
}
