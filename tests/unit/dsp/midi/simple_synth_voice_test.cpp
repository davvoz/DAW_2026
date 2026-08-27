#include "dsp/midi/simple_synth_voice.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

namespace daw::dsp::midi {
namespace {

constexpr double kSampleRate = 48000.0;
// Mirrors the private constants in simple_synth_voice.cpp (see its header
// comment): this test independently re-derives the full envelope+oscillator
// formula from that documented spec, rather than re-calling production
// code, so it actually exercises the shape of the computation (same
// discipline as the VST3 float-widening test, Fase 10).
constexpr float kAttackSeconds = 0.005f;
constexpr float kReleaseSeconds = 0.05f;

// noteOffSample == npos means the note is never released within the span.
std::vector<float> expectedSignal(float frequencyHz, float velocityGain, std::size_t numSamples,
                                   std::size_t noteOffSample = std::numeric_limits<std::size_t>::max()) {
    std::vector<float> out(numSamples, 0.0f);
    enum class Stage { Attack, Sustain, Release, Idle };
    Stage stage = Stage::Attack;
    double phase = 0.0;
    float envelope = 0.0f;
    const double phaseIncrement = 2.0 * std::numbers::pi * static_cast<double>(frequencyHz) / kSampleRate;
    const float attackStep = 1.0f / (kAttackSeconds * static_cast<float>(kSampleRate));
    const float releaseStep = 1.0f / (kReleaseSeconds * static_cast<float>(kSampleRate));

    for (std::size_t i = 0; i < numSamples; ++i) {
        if (i == noteOffSample && stage != Stage::Idle) {
            stage = Stage::Release;
        }
        if (stage == Stage::Idle) {
            continue;  // production's render() breaks entirely once idle, leaving the rest of the buffer untouched.
        }
        if (stage == Stage::Attack) {
            envelope += attackStep;
            if (envelope >= 1.0f) {
                envelope = 1.0f;
                stage = Stage::Sustain;
            }
        } else if (stage == Stage::Release) {
            envelope -= releaseStep;
            if (envelope <= 0.0f) {
                envelope = 0.0f;
                stage = Stage::Idle;
            }
        }
        out[i] = velocityGain * envelope * static_cast<float>(std::sin(phase));
        phase += phaseIncrement;
        if (phase >= 2.0 * std::numbers::pi) {
            phase -= 2.0 * std::numbers::pi;
        }
    }
    return out;
}

TEST(SimpleSynthVoiceTest, IsInactiveBeforeAnyNoteOn) {
    SimpleSynthVoice voice;
    EXPECT_FALSE(voice.isActive());
}

TEST(SimpleSynthVoiceTest, NoteOnActivatesTheVoice) {
    SimpleSynthVoice voice;
    voice.noteOn(440.0f, 1.0f);
    EXPECT_TRUE(voice.isActive());
}

TEST(SimpleSynthVoiceTest, RenderMatchesTheDocumentedEnvelopeAndOscillatorFormulaThroughAttackAndSustain) {
    constexpr std::size_t kNumSamples = 2000;  // well past the ~240-sample attack at 48kHz
    SimpleSynthVoice voice;
    voice.noteOn(440.0f, 0.8f);

    std::vector<float> out(kNumSamples, 0.0f);
    voice.render(out, kSampleRate);

    const std::vector<float> expected = expectedSignal(440.0f, 0.8f, kNumSamples);
    for (std::size_t i = 0; i < kNumSamples; ++i) {
        ASSERT_NEAR(out[i], expected[i], 1e-4f) << "sample " << i;
    }
}

TEST(SimpleSynthVoiceTest, NoteOffReleasesFromWhereverTheEnvelopeCurrentlyIsNoClick) {
    // Release triggered mid-attack (sample 50, well before the ~240-sample
    // attack completes) — the reference formula releases from whatever
    // envelope level attack had reached, not from 1.0.
    constexpr std::size_t kNoteOffSample = 50;
    constexpr std::size_t kNumSamples = 500;
    SimpleSynthVoice voice;
    voice.noteOn(440.0f, 1.0f);

    std::vector<float> out(kNumSamples, 0.0f);
    // Render up to the note-off point, trigger it, then render the rest —
    // mirrors how MidiClipPlayerNode calls render() in two segments split
    // at a mid-block event.
    std::span<float> firstSegment(out.data(), kNoteOffSample);
    voice.render(firstSegment, kSampleRate);
    voice.noteOff();
    std::span<float> secondSegment(out.data() + kNoteOffSample, kNumSamples - kNoteOffSample);
    voice.render(secondSegment, kSampleRate);

    const std::vector<float> expected = expectedSignal(440.0f, 1.0f, kNumSamples, kNoteOffSample);
    for (std::size_t i = 0; i < kNumSamples; ++i) {
        ASSERT_NEAR(out[i], expected[i], 1e-4f) << "sample " << i;
    }
}

TEST(SimpleSynthVoiceTest, BecomesInactiveOnceReleaseCompletes) {
    constexpr std::size_t kNumSamples = 4000;  // attack (~240) + release (~2400) at 48kHz, with margin
    SimpleSynthVoice voice;
    voice.noteOn(440.0f, 1.0f);

    std::vector<float> out(kNumSamples, 0.0f);
    std::span<float> firstSegment(out.data(), 100);
    voice.render(firstSegment, kSampleRate);
    voice.noteOff();
    std::span<float> secondSegment(out.data() + 100, kNumSamples - 100);
    voice.render(secondSegment, kSampleRate);

    EXPECT_FALSE(voice.isActive());
}

TEST(SimpleSynthVoiceTest, RenderIsAdditiveNotOverwriting) {
    constexpr std::size_t kNumSamples = 300;
    constexpr float kPreExistingValue = 0.25f;
    SimpleSynthVoice voice;
    voice.noteOn(440.0f, 1.0f);
    std::vector<float> out(kNumSamples, kPreExistingValue);
    voice.render(out, kSampleRate);

    // Decisive, not just "non-zero": every sample must equal the
    // pre-existing content plus exactly what a fresh voice would have
    // produced into a zeroed buffer — polyphony relies on this being
    // additive, not an overwrite that happens to look non-zero.
    const std::vector<float> expected = expectedSignal(440.0f, 1.0f, kNumSamples);
    for (std::size_t i = 0; i < kNumSamples; ++i) {
        ASSERT_NEAR(out[i], kPreExistingValue + expected[i], 1e-4f) << "sample " << i;
    }
}

}  // namespace
}  // namespace daw::dsp::midi
