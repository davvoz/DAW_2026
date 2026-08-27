#include "dsp/midi/simple_synth_voice.hpp"

#include <cmath>
#include <numbers>

namespace daw::dsp::midi {

namespace {
constexpr float kAttackSeconds = 0.005f;
constexpr float kReleaseSeconds = 0.05f;
}  // namespace

void SimpleSynthVoice::noteOn(float frequencyHz, float velocityGain) noexcept {
    stage_ = Stage::Attack;
    phase_ = 0.0;
    frequencyHz_ = frequencyHz;
    velocityGain_ = velocityGain;
    envelopeLevel_ = 0.0f;
}

void SimpleSynthVoice::noteOff() noexcept {
    if (stage_ != Stage::Idle) {
        stage_ = Stage::Release;
    }
}

bool SimpleSynthVoice::isActive() const noexcept {
    return stage_ != Stage::Idle;
}

void SimpleSynthVoice::render(std::span<float> out, double sampleRate) noexcept {
    if (stage_ == Stage::Idle || sampleRate <= 0.0) {
        return;
    }

    const double phaseIncrement = 2.0 * std::numbers::pi * static_cast<double>(frequencyHz_) / sampleRate;
    const float attackStep = 1.0f / (kAttackSeconds * static_cast<float>(sampleRate));
    const float releaseStep = 1.0f / (kReleaseSeconds * static_cast<float>(sampleRate));

    for (float& sample : out) {
        if (stage_ == Stage::Idle) {
            break;
        }

        if (stage_ == Stage::Attack) {
            envelopeLevel_ += attackStep;
            if (envelopeLevel_ >= 1.0f) {
                envelopeLevel_ = 1.0f;
                stage_ = Stage::Sustain;
            }
        } else if (stage_ == Stage::Release) {
            envelopeLevel_ -= releaseStep;
            if (envelopeLevel_ <= 0.0f) {
                envelopeLevel_ = 0.0f;
                stage_ = Stage::Idle;
            }
        }

        sample += velocityGain_ * envelopeLevel_ * static_cast<float>(std::sin(phase_));

        phase_ += phaseIncrement;
        if (phase_ >= 2.0 * std::numbers::pi) {
            phase_ -= 2.0 * std::numbers::pi;
        }
    }
}

}  // namespace daw::dsp::midi
