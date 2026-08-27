#include "core/tempo/metronome_scheduler.hpp"

#include <gtest/gtest.h>

namespace daw::core::tempo {
namespace {

TEST(MetronomeSchedulerTest, ConstantTempoProducesEvenlySpacedClicksWithBarAccents) {
    const TempoMap tempoMap;      // 120 BPM constant
    const TimeSignatureMap timeSigMap;  // 4/4

    const double sampleRate = 48000.0;
    const auto events = scheduleMetronomeClicks(tempoMap, timeSigMap, sampleRate, 0.0, 2.0);

    // 120 BPM = 0.5s per beat: beats at 0, 0.5, 1.0, 1.5 fall inside [0, 2.0).
    ASSERT_EQ(events.size(), 4u);
    EXPECT_EQ(events[0].sampleOffset, 0u);
    EXPECT_TRUE(events[0].isAccent);  // beat 0 is bar 0's downbeat
    EXPECT_EQ(events[1].sampleOffset, static_cast<std::uint32_t>(0.5 * sampleRate));
    EXPECT_FALSE(events[1].isAccent);
    EXPECT_FALSE(events[2].isAccent);
    EXPECT_FALSE(events[3].isAccent);
}

TEST(MetronomeSchedulerTest, NextBarAfterFourBeatsIsAccented) {
    const TempoMap tempoMap;
    const TimeSignatureMap timeSigMap;

    // Beat 4 (2 seconds at 120 BPM) starts bar 1: request a window that
    // only contains that single click.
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

    // As tempo ramps up, later inter-click gaps must be smaller than the
    // first one (clicks get closer together as BPM rises).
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

}  // namespace
}  // namespace daw::core::tempo
