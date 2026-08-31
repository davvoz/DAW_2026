#include "gui/arrangement/grid_snap.hpp"

#include <gtest/gtest.h>

#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"

namespace daw::gui::arrangement {
namespace {

// Default TempoMap is a constant 120 BPM (1 beat == 0.5s); default TimeSignatureMap is 4/4,
// which yields a 1-beat grid resolution everywhere.
TEST(GridSnapTest, GridResolutionAtDefaultTimeSignatureIsOneBeat) {
    const daw::core::tempo::TimeSignatureMap timeSignatureMap;
    EXPECT_DOUBLE_EQ(gridResolutionBeatsAt(0.0, timeSignatureMap), 1.0);
    EXPECT_DOUBLE_EQ(gridResolutionBeatsAt(37.5, timeSignatureMap), 1.0);
}

TEST(GridSnapTest, SnapSecondsRoundsToNearestBeatWhenEnabled) {
    const daw::core::tempo::TempoMap tempoMap;
    const daw::core::tempo::TimeSignatureMap timeSignatureMap;
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/true};

    // 0.74s -> 1.48 beats -> rounds to 1 beat -> 0.5s.
    EXPECT_NEAR(snapSecondsToGrid(0.74, snap), 0.5, 1e-9);
    // 0.20s -> 0.4 beats -> rounds to 0 beats -> 0.0s.
    EXPECT_NEAR(snapSecondsToGrid(0.20, snap), 0.0, 1e-9);
}

TEST(GridSnapTest, SnapSecondsIsIdentityWhenDisabled) {
    const daw::core::tempo::TempoMap tempoMap;
    const daw::core::tempo::TimeSignatureMap timeSignatureMap;
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/false};

    EXPECT_DOUBLE_EQ(snapSecondsToGrid(0.74, snap), 0.74);
}

TEST(GridSnapTest, SnapBeatsRoundsToNearestGridStepWhenEnabled) {
    const daw::core::tempo::TempoMap tempoMap;
    const daw::core::tempo::TimeSignatureMap timeSignatureMap;
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/true};

    EXPECT_DOUBLE_EQ(snapBeatsToGrid(1.3, snap), 1.0);
    EXPECT_DOUBLE_EQ(snapBeatsToGrid(1.6, snap), 2.0);
}

TEST(GridSnapTest, SnapBeatsIsIdentityWhenDisabled) {
    const daw::core::tempo::TempoMap tempoMap;
    const daw::core::tempo::TimeSignatureMap timeSignatureMap;
    const SnapContext snap{tempoMap, timeSignatureMap, /*enabled=*/false};

    EXPECT_DOUBLE_EQ(snapBeatsToGrid(1.3, snap), 1.3);
}

}
}
