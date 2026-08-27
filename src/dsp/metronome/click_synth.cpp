#include "dsp/metronome/click_synth.hpp"

#include <cmath>
#include <numbers>

namespace daw::dsp::metronome {

namespace {
constexpr double kAccentFrequencyHz = 1567.0;
constexpr double kRegularFrequencyHz = 1046.5;
constexpr double kDecayTimeConstantSeconds = 0.005;
}  // namespace

void synthesizeClick(std::span<float> output, double sampleRate, bool accent) noexcept {
    if (output.empty() || sampleRate <= 0.0) {
        return;
    }

    const double frequencyHz = accent ? kAccentFrequencyHz : kRegularFrequencyHz;
    const double angularStep = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    const double decayPerSample = std::exp(-1.0 / (kDecayTimeConstantSeconds * sampleRate));

    double phase = 0.0;
    double envelope = 1.0;
    for (float& sample : output) {
        sample = static_cast<float>(envelope * std::sin(phase));
        phase += angularStep;
        envelope *= decayPerSample;
    }
}

}  // namespace daw::dsp::metronome
