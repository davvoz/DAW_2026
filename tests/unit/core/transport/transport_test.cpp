#include "core/transport/transport.hpp"

#include <gtest/gtest.h>

#include "core/looping/loop_region.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::core::transport {
namespace {

constexpr double kSampleRate = 48000.0;

TEST(TransportTest, StartsStoppedAtZero) {
    const Transport transport;
    EXPECT_EQ(transport.state(), TransportState::Stopped);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 0.0);
}

TEST(TransportTest, PlayThenAdvanceMovesPositionByExactBlockDuration) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;

    transport.play();
    const AdvanceResult result = transport.advance(48000, kSampleRate, tempoMap);

    EXPECT_DOUBLE_EQ(result.windowStartSeconds, 0.0);
    EXPECT_DOUBLE_EQ(result.windowEndSeconds, 1.0);
    EXPECT_FALSE(result.didLoop);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 1.0);
}

TEST(TransportTest, AdvanceWhileStoppedIsNoOp) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;

    const AdvanceResult result = transport.advance(48000, kSampleRate, tempoMap);
    EXPECT_DOUBLE_EQ(result.windowStartSeconds, 0.0);
    EXPECT_DOUBLE_EQ(result.windowEndSeconds, 0.0);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 0.0);
}

TEST(TransportTest, AdvanceWhilePausedIsNoOp) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;

    transport.play();
    const AdvanceResult afterPlay = transport.advance(48000, kSampleRate, tempoMap);
    static_cast<void>(afterPlay);
    transport.pause();
    EXPECT_EQ(transport.state(), TransportState::Paused);

    const AdvanceResult afterPause = transport.advance(48000, kSampleRate, tempoMap);
    static_cast<void>(afterPause);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 1.0);
}

TEST(TransportTest, StopResetsPositionToZero) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;

    transport.play();
    const AdvanceResult afterPlay = transport.advance(48000, kSampleRate, tempoMap);
    static_cast<void>(afterPlay);
    transport.stop();

    EXPECT_EQ(transport.state(), TransportState::Stopped);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 0.0);
}

TEST(TransportTest, SeekToSecondsClampsNegativeToZero) {
    Transport transport;
    transport.seekToSeconds(-5.0);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 0.0);

    transport.seekToSeconds(3.0);
    EXPECT_DOUBLE_EQ(transport.positionSeconds(), 3.0);
}

TEST(TransportTest, LoopWrapsInFreeSyncModeDirectlyInSeconds) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;

    transport.setLoopRegion(daw::core::looping::LoopRegion{2.0, 4.0, daw::core::looping::LoopSyncMode::FreeSync});
    transport.setLoopEnabled(true);
    transport.seekToSeconds(3.5);
    transport.play();

    const AdvanceResult result = transport.advance(48000, kSampleRate, tempoMap);
    EXPECT_TRUE(result.didLoop);
    EXPECT_NEAR(transport.positionSeconds(), 2.5, 1e-9);
}

TEST(TransportTest, LoopWrapsInBeatSyncModeAcrossATempoChange) {

    daw::core::tempo::TempoMap tempoMap;
    tempoMap.movePoint(0, daw::core::tempo::TempoPoint{0.0, 120.0, daw::core::tempo::TempoCurveType::Jump});
    tempoMap.insertPoint(daw::core::tempo::TempoPoint{6.0, 240.0, daw::core::tempo::TempoCurveType::Jump});

    Transport transport;
    transport.setLoopRegion(daw::core::looping::LoopRegion{4.0, 8.0, daw::core::looping::LoopSyncMode::BeatSync});
    transport.setLoopEnabled(true);

    transport.seekToSeconds(3.375);
    transport.play();

    const auto numFrames = static_cast<std::uint32_t>(0.25 * kSampleRate);
    const AdvanceResult result = transport.advance(numFrames, kSampleRate, tempoMap);

    EXPECT_TRUE(result.didLoop);
    EXPECT_NEAR(transport.positionBeats(tempoMap), 4.5, 1e-6);
    EXPECT_NEAR(transport.positionSeconds(), 2.25, 1e-6);
}

TEST(TransportTest, MusicalPositionCombinesTempoMapAndTimeSignatureMap) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;
    const daw::core::tempo::TimeSignatureMap timeSigMap;

    transport.seekToSeconds(5.0);
    const daw::core::tempo::MusicalPosition pos = transport.musicalPosition(tempoMap, timeSigMap);

    EXPECT_EQ(pos.bar, 2);
    EXPECT_EQ(pos.beatInBar, 2u);
    EXPECT_EQ(pos.tick, 0u);
}

}
}
