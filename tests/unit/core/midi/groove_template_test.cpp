#include "core/midi/groove_template.hpp"

#include <gtest/gtest.h>

namespace daw::core::midi {
namespace {

TEST(GrooveTemplateTest, MakeSwingLeavesOnBeatStepUnchanged) {
    const GrooveTemplate groove = GrooveTemplate::makeSwing(0.25, 75.0f);
    ASSERT_EQ(groove.steps.size(), 2u);
    EXPECT_NEAR(groove.steps[0].timingOffsetBeats, 0.0, 1e-9);
    EXPECT_FLOAT_EQ(groove.steps[0].velocityScale, 1.0f);
}

TEST(GrooveTemplateTest, MakeSwingDelaysTheOffBeatStepProportionallyToSwingPercent) {
    // swingPercent=75 on a 0.25-beat grid: (0.75 - 0.5) * 2 * 0.25 = 0.125.
    const GrooveTemplate groove = GrooveTemplate::makeSwing(0.25, 75.0f);
    EXPECT_NEAR(groove.steps[1].timingOffsetBeats, 0.125, 1e-9);
}

TEST(GrooveTemplateTest, MakeSwingAtFiftyPercentIsStraight) {
    const GrooveTemplate groove = GrooveTemplate::makeSwing(0.25, 50.0f);
    EXPECT_NEAR(groove.steps[0].timingOffsetBeats, 0.0, 1e-9);
    EXPECT_NEAR(groove.steps[1].timingOffsetBeats, 0.0, 1e-9);
}

TEST(GrooveTemplateTest, ApplyGrooveCyclesThroughStepsByBeatPosition) {
    GrooveTemplate groove;
    groove.stepGridBeats = 0.25;
    groove.steps = {
        GrooveStep{.timingOffsetBeats = 0.0, .velocityScale = 1.0f},
        GrooveStep{.timingOffsetBeats = 0.125, .velocityScale = 1.0f},
    };

    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.0, .durationBeats = 0.25},   // step 0
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.3, .durationBeats = 0.25},   // step 1
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.6, .durationBeats = 0.25},   // step 2 % 2 = 0
    };
    applyGroove(notes, groove);

    EXPECT_NEAR(notes[0].startBeat, 0.0, 1e-9);
    EXPECT_NEAR(notes[1].startBeat, 0.3 + 0.125, 1e-9);
    EXPECT_NEAR(notes[2].startBeat, 0.6, 1e-9);
}

TEST(GrooveTemplateTest, ApplyGrooveScalesAndClampsVelocity) {
    GrooveTemplate groove;
    groove.stepGridBeats = 0.25;
    groove.steps = {
        GrooveStep{.timingOffsetBeats = 0.0, .velocityScale = 0.5f},
        GrooveStep{.timingOffsetBeats = 0.0, .velocityScale = 1.5f},
    };

    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.0, .durationBeats = 0.25},  // step 0: 50
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.3, .durationBeats = 0.25},  // step 1: 150 -> clamp 127
    };
    applyGroove(notes, groove);

    EXPECT_EQ(notes[0].velocity, 50);
    EXPECT_EQ(notes[1].velocity, 127);
}

TEST(GrooveTemplateTest, ApplyGrooveIsANoOpWithEmptySteps) {
    GrooveTemplate groove;
    groove.stepGridBeats = 0.25;

    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 0.3, .durationBeats = 0.25},
    };
    applyGroove(notes, groove);
    EXPECT_NEAR(notes[0].startBeat, 0.3, 1e-9);
}

}  // namespace
}  // namespace daw::core::midi
