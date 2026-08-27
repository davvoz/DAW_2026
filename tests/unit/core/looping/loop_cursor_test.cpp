#include "core/looping/loop_cursor.hpp"

#include <gtest/gtest.h>

namespace daw::core::looping {
namespace {

TEST(LoopCursorTest, PositionBeforeRegionPassesThroughUnchanged) {
    const LoopCursor cursor(LoopRegion{4.0, 8.0});
    EXPECT_DOUBLE_EQ(cursor.wrap(1.0), 1.0);
    EXPECT_DOUBLE_EQ(cursor.wrap(3.999), 3.999);
}

TEST(LoopCursorTest, PositionInsideRegionIsUnchanged) {
    const LoopCursor cursor(LoopRegion{4.0, 8.0});
    EXPECT_DOUBLE_EQ(cursor.wrap(4.0), 4.0);
    EXPECT_DOUBLE_EQ(cursor.wrap(6.5), 6.5);
    EXPECT_DOUBLE_EQ(cursor.wrap(7.999), 7.999);
}

TEST(LoopCursorTest, PositionPastEndWrapsBackToStart) {
    const LoopCursor cursor(LoopRegion{4.0, 8.0});  // length 4
    EXPECT_DOUBLE_EQ(cursor.wrap(8.0), 4.0);
    EXPECT_DOUBLE_EQ(cursor.wrap(9.5), 5.5);
}

TEST(LoopCursorTest, MultipleWrapsAreHandledInOneCall) {
    const LoopCursor cursor(LoopRegion{0.0, 4.0});  // length 4
    EXPECT_DOUBLE_EQ(cursor.wrap(4.0 * 10 + 1.5), 1.5);
}

TEST(LoopCursorTest, DegenerateRegionAlwaysReturnsStartInsteadOfDividingByZero) {
    const LoopCursor zeroLength(LoopRegion{4.0, 4.0});
    EXPECT_DOUBLE_EQ(zeroLength.wrap(100.0), 4.0);

    const LoopCursor negativeLength(LoopRegion{4.0, 2.0});
    EXPECT_DOUBLE_EQ(negativeLength.wrap(100.0), 4.0);
}

TEST(LoopCursorTest, SetRegionChangesSubsequentWraps) {
    LoopCursor cursor(LoopRegion{0.0, 4.0});
    cursor.setRegion(LoopRegion{10.0, 12.0});
    EXPECT_DOUBLE_EQ(cursor.region().startPosition, 10.0);
    EXPECT_DOUBLE_EQ(cursor.wrap(13.0), 11.0);
}

}  // namespace
}  // namespace daw::core::looping
