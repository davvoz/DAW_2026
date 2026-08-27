#include "core/looping/loop_region.hpp"

#include <gtest/gtest.h>

namespace daw::core::looping {
namespace {

TEST(LoopRegionTest, LengthIsEndMinusStart) {
    const LoopRegion region{2.0, 6.0, LoopSyncMode::BeatSync};
    EXPECT_DOUBLE_EQ(region.length(), 4.0);
}

TEST(LoopRegionTest, IsValidWhenEndIsAfterStart) {
    EXPECT_TRUE((LoopRegion{0.0, 4.0}.isValid()));
    EXPECT_FALSE((LoopRegion{4.0, 4.0}.isValid()));
    EXPECT_FALSE((LoopRegion{4.0, 0.0}.isValid()));
}

}  // namespace
}  // namespace daw::core::looping
