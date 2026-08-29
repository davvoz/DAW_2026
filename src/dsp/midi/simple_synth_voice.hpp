#pragma once

#include <span>

namespace daw::dsp::midi {

class SimpleSynthVoice {
public:

    void noteOn(float frequencyHz, float velocityGain) noexcept;

    void noteOff() noexcept;

    [[nodiscard]] bool isActive() const noexcept;

    void render(std::span<float> out, double sampleRate) noexcept;

private:
    enum class Stage { Idle, Attack, Sustain, Release };

    Stage stage_{Stage::Idle};
    double phase_{0.0};
    float frequencyHz_{440.0f};
    float velocityGain_{0.0f};
    float envelopeLevel_{0.0f};
};

}
