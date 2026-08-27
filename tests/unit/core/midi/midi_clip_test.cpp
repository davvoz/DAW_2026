#include "core/midi/midi_clip.hpp"

#include <gtest/gtest.h>

namespace daw::core::midi {
namespace {

TEST(MidiClipTest, CcValueAtBeatReturnsNulloptBeforeTheFirstEvent) {
    const std::vector<MidiCcEvent> events{
        {.controller = 7, .value = 100, .channel = 0, .beat = 4.0},
    };
    EXPECT_FALSE(ccValueAtBeat(events, 7, 0, 2.0).has_value());
}

TEST(MidiClipTest, CcValueAtBeatReturnsTheLastEventAtOrBeforeTheQuery) {
    const std::vector<MidiCcEvent> events{
        {.controller = 7, .value = 100, .channel = 0, .beat = 0.0},
        {.controller = 7, .value = 40, .channel = 0, .beat = 4.0},
        {.controller = 7, .value = 10, .channel = 0, .beat = 8.0},
    };
    EXPECT_EQ(ccValueAtBeat(events, 7, 0, 5.0), 40);
}

TEST(MidiClipTest, CcValueAtBeatIsInclusiveOfAnExactMatch) {
    const std::vector<MidiCcEvent> events{
        {.controller = 7, .value = 100, .channel = 0, .beat = 0.0},
        {.controller = 7, .value = 40, .channel = 0, .beat = 4.0},
    };
    EXPECT_EQ(ccValueAtBeat(events, 7, 0, 4.0), 40);
}

TEST(MidiClipTest, CcValueAtBeatIgnoresEventsOnADifferentControllerOrChannel) {
    const std::vector<MidiCcEvent> events{
        {.controller = 1, .value = 64, .channel = 0, .beat = 0.0},
        {.controller = 7, .value = 100, .channel = 1, .beat = 0.0},
    };
    EXPECT_FALSE(ccValueAtBeat(events, 7, 0, 10.0).has_value());
}

}  // namespace
}  // namespace daw::core::midi
