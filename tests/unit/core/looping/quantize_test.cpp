#include "core/looping/quantize.hpp"

#include <gtest/gtest.h>

namespace daw::core::looping {
namespace {

TEST(QuantizeTest, ExactGridMultipleReturnsItself) {
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(8.0, 4.0), 8.0);
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(0.0, 4.0), 0.0);
}

TEST(QuantizeTest, NonMultipleRoundsUpToNextBoundary) {
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(9.0, 4.0), 12.0);
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(0.1, 4.0), 4.0);
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(3.9, 1.0), 4.0);
}

TEST(QuantizeTest, NeverRoundsDown) {
    // The whole point of launch quantization: it must never trigger earlier
    // than requested.
    for (double beat = 0.0; beat < 8.0; beat += 0.37) {
        EXPECT_GE(nextQuantizedBeat(beat, 1.0), beat);
    }
}

TEST(QuantizeTest, NonPositiveGridReturnsPositionUnchanged) {
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(5.5, 0.0), 5.5);
    EXPECT_DOUBLE_EQ(nextQuantizedBeat(5.5, -1.0), 5.5);
}

}  // namespace
}  // namespace daw::core::looping
