#include "dsp/midi/simple_synth_voice.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

namespace daw::dsp::midi {
namespace {

constexpr double kSampleRate = 48000.0;

constexpr float kAttackSeconds = 0.005f;
constexpr float kReleaseSeconds = 0.05f;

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
            continue;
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
    constexpr std::size_t kNumSamples = 2000;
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

    constexpr std::size_t kNoteOffSample = 50;
    constexpr std::size_t kNumSamples = 500;
    SimpleSynthVoice voice;
    voice.noteOn(440.0f, 1.0f);

    std::vector<float> out(kNumSamples, 0.0f);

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
    constexpr std::size_t kNumSamples = 4000;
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

    const std::vector<float> expected = expectedSignal(440.0f, 1.0f, kNumSamples);
    for (std::size_t i = 0; i < kNumSamples; ++i) {
        ASSERT_NEAR(out[i], kPreExistingValue + expected[i], 1e-4f) << "sample " << i;
    }
}

}
}
