#include "core/tempo/metronome_scheduler.hpp"

#include <gtest/gtest.h>

namespace daw::core::tempo {
namespace {

TEST(MetronomeSchedulerTest, ConstantTempoProducesEvenlySpacedClicksWithBarAccents) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSigMap;

    const double sampleRate = 48000.0;
    const auto events = scheduleMetronomeClicks(tempoMap, timeSigMap, sampleRate, 0.0, 2.0);

    ASSERT_EQ(events.size(), 4u);
    EXPECT_EQ(events[0].sampleOffset, 0u);
    EXPECT_TRUE(events[0].isAccent);
    EXPECT_EQ(events[1].sampleOffset, static_cast<std::uint32_t>(0.5 * sampleRate));
    EXPECT_FALSE(events[1].isAccent);
    EXPECT_FALSE(events[2].isAccent);
    EXPECT_FALSE(events[3].isAccent);
}

TEST(MetronomeSchedulerTest, NextBarAfterFourBeatsIsAccented) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSigMap;

    const auto events = scheduleMetronomeClicks(tempoMap, timeSigMap, 48000.0, 1.9, 2.1);
    ASSERT_EQ(events.size(), 1u);
    EXPECT_TRUE(events[0].isAccent);
}

TEST(MetronomeSchedulerTest, TempoRampChangesClickSpacing) {
    TempoMap tempoMap;
    tempoMap.movePoint(0, TempoPoint{0.0, 120.0, TempoCurveType::Ramp});
    tempoMap.insertPoint(TempoPoint{16.0, 240.0, TempoCurveType::Jump});
    const TimeSignatureMap timeSigMap;

    const auto events = scheduleMetronomeClicks(tempoMap, timeSigMap, 48000.0, 0.0, 20.0);
    ASSERT_GE(events.size(), 3u);

    const auto gap = [&](std::size_t i) {
        return events[i + 1].sampleOffset - events[i].sampleOffset;
    };
    EXPECT_LT(gap(events.size() - 2), gap(0));
}

TEST(MetronomeSchedulerTest, EmptyOrInvalidWindowProducesNoEvents) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSigMap;

    EXPECT_TRUE(scheduleMetronomeClicks(tempoMap, timeSigMap, 48000.0, 1.0, 1.0).empty());
    EXPECT_TRUE(scheduleMetronomeClicks(tempoMap, timeSigMap, 48000.0, 2.0, 1.0).empty());
    EXPECT_TRUE(scheduleMetronomeClicks(tempoMap, timeSigMap, 0.0, 0.0, 1.0).empty());
}

}
}
