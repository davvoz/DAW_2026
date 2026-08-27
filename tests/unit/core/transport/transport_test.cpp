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
    const daw::core::tempo::TempoMap tempoMap;  // unused for this advance, no loop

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
    const AdvanceResult afterPlay = transport.advance(48000, kSampleRate, tempoMap);  // position -> 1.0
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

    // Advancing by 1.0s takes the raw position to 4.5, which wraps into
    // [2, 4) with length 2: offset = fmod(4.5 - 2, 2) = 0.5 -> 2.5.
    const AdvanceResult result = transport.advance(48000, kSampleRate, tempoMap);
    EXPECT_TRUE(result.didLoop);
    EXPECT_NEAR(transport.positionSeconds(), 2.5, 1e-9);
}

TEST(TransportTest, LoopWrapsInBeatSyncModeAcrossATempoChange) {
    // 4-beat loop [4, 8) that straddles a tempo change at beat 6
    // (120 -> 240 BPM): a correct BeatSync wrap must operate in beat-space,
    // not naively in seconds, or the loop would drift out of musical sync
    // the moment it crosses the tempo change. See ARCHITECTURE.md Fase 8,
    // decisione 3 (this is exactly the risk the Fase 6 Design Review
    // flagged and deferred to this phase).
    daw::core::tempo::TempoMap tempoMap;
    tempoMap.movePoint(0, daw::core::tempo::TempoPoint{0.0, 120.0, daw::core::tempo::TempoCurveType::Jump});
    tempoMap.insertPoint(daw::core::tempo::TempoPoint{6.0, 240.0, daw::core::tempo::TempoCurveType::Jump});

    Transport transport;
    transport.setLoopRegion(daw::core::looping::LoopRegion{4.0, 8.0, daw::core::looping::LoopSyncMode::BeatSync});
    transport.setLoopEnabled(true);

    // Beat 7.5 = 3.0s (first 6 beats @120) + 1.5 beats @240 (0.375s) = 3.375s.
    transport.seekToSeconds(3.375);
    transport.play();

    // Advance by exactly 0.25s = 1 beat @240 BPM: raw beat goes 7.5 -> 8.5,
    // past the loop end (beat 8), wrapping to beat 4.5 (offset 0.5 into the
    // 4-beat region). beatToSeconds(4.5) = 4.5 * 60/120 = 2.25s.
    const auto numFrames = static_cast<std::uint32_t>(0.25 * kSampleRate);
    const AdvanceResult result = transport.advance(numFrames, kSampleRate, tempoMap);

    EXPECT_TRUE(result.didLoop);
    EXPECT_NEAR(transport.positionBeats(tempoMap), 4.5, 1e-6);
    EXPECT_NEAR(transport.positionSeconds(), 2.25, 1e-6);
}

TEST(TransportTest, MusicalPositionCombinesTempoMapAndTimeSignatureMap) {
    Transport transport;
    const daw::core::tempo::TempoMap tempoMap;              // 120 BPM constant
    const daw::core::tempo::TimeSignatureMap timeSigMap;    // 4/4

    transport.seekToSeconds(5.0);  // 10 beats at 120 BPM
    const daw::core::tempo::MusicalPosition pos = transport.musicalPosition(tempoMap, timeSigMap);

    EXPECT_EQ(pos.bar, 2);
    EXPECT_EQ(pos.beatInBar, 2u);
    EXPECT_EQ(pos.tick, 0u);
}

}  // namespace
}  // namespace daw::core::transport
