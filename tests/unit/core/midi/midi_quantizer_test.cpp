#include "core/midi/midi_quantizer.hpp"

#include <gtest/gtest.h>

namespace daw::core::midi {
namespace {

TEST(MidiQuantizerTest, FullStrengthSnapsExactlyToTheNearestGridLine) {
    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 1.1, .durationBeats = 1.0},
    };
    quantizeNotes(notes, QuantizeSettings{.gridResolutionBeats = 0.25, .strengthPercent = 100.0f});
    EXPECT_NEAR(notes[0].startBeat, 1.0, 1e-9);
}

TEST(MidiQuantizerTest, HalfStrengthMovesHalfwayToTheGridLine) {
    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 1.1, .durationBeats = 1.0},
    };
    quantizeNotes(notes, QuantizeSettings{.gridResolutionBeats = 0.25, .strengthPercent = 50.0f});
    // Nearest grid line to 1.1 (grid 0.25) is 1.0; halfway between 1.1 and 1.0 is 1.05.
    EXPECT_NEAR(notes[0].startBeat, 1.05, 1e-9);
}

TEST(MidiQuantizerTest, ZeroStrengthLeavesNotesUnchanged) {
    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 1.1, .durationBeats = 1.0},
    };
    quantizeNotes(notes, QuantizeSettings{.gridResolutionBeats = 0.25, .strengthPercent = 0.0f});
    EXPECT_NEAR(notes[0].startBeat, 1.1, 1e-9);
}

TEST(MidiQuantizerTest, NonPositiveGridResolutionIsANoOp) {
    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 1.1, .durationBeats = 1.0},
    };
    quantizeNotes(notes, QuantizeSettings{.gridResolutionBeats = 0.0, .strengthPercent = 100.0f});
    EXPECT_NEAR(notes[0].startBeat, 1.1, 1e-9);
}

TEST(MidiQuantizerTest, QuantizeNoteEndsSnapsTheEndAndRecomputesDuration) {
    std::vector<MidiNoteEvent> notes{
        // start 1.1 -> 1.0 (grid 0.25); end 1.1+0.3=1.4 -> nearest 0.25 grid line is 1.5.
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 1.1, .durationBeats = 0.3},
    };
    quantizeNotes(notes,
                   QuantizeSettings{.gridResolutionBeats = 0.25, .strengthPercent = 100.0f, .quantizeNoteEnds = true});
    EXPECT_NEAR(notes[0].startBeat, 1.0, 1e-9);
    EXPECT_NEAR(notes[0].durationBeats, 0.5, 1e-9);
}

TEST(MidiQuantizerTest, WithoutQuantizeNoteEndsDurationIsUntouched) {
    std::vector<MidiNoteEvent> notes{
        {.pitch = 60, .velocity = 100, .channel = 0, .startBeat = 1.1, .durationBeats = 0.3},
    };
    quantizeNotes(notes, QuantizeSettings{.gridResolutionBeats = 0.25, .strengthPercent = 100.0f});
    EXPECT_NEAR(notes[0].durationBeats, 0.3, 1e-9);
}

}  // namespace
}  // namespace daw::core::midi
