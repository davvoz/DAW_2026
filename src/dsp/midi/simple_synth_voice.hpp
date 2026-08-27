#pragma once

#include <span>

namespace daw::dsp::midi {

// One polyphonic voice for MidiClipPlayerNode's built-in verification synth
// (see ARCHITECTURE.md Fase 12, decisione 6): a sine oscillator plus a
// 3-stage Attack/Sustain/Release envelope (no separate Decay/Sustain-level —
// deliberately minimal, a placeholder test synth, not a definitive
// instrument engine). Independent of Core/MIDI types, same principle as
// dsp/looping/loop_crossfade.cpp and dsp/metronome/click_synth.cpp: takes
// frequency/velocity directly rather than a MIDI pitch number — pitch ->
// frequency conversion (core::midi::midiNoteToFrequencyHz) is the caller's
// (MidiClipPlayerNode's) job, so that formula isn't duplicated here.
//
// Not realtime-unsafe by construction: no allocation, no I/O. Callers own
// the voice's lifetime and reuse it across process() calls.
class SimpleSynthVoice {
public:
    // `frequencyHz`: oscillator frequency. `velocityGain`: 0-1, linear.
    void noteOn(float frequencyHz, float velocityGain) noexcept;

    // Starts the release stage from wherever the envelope currently is (no
    // click even if called mid-attack). No-op if already idle/releasing.
    void noteOff() noexcept;

    [[nodiscard]] bool isActive() const noexcept;

    // Adds this voice's signal into `out` (mixes additively, does not
    // overwrite — callers may have other voices contributing to the same
    // buffer), advancing internal phase/envelope by out.size() samples.
    // A no-op if the voice is idle.
    void render(std::span<float> out, double sampleRate) noexcept;

private:
    enum class Stage { Idle, Attack, Sustain, Release };

    Stage stage_{Stage::Idle};
    double phase_{0.0};
    float frequencyHz_{440.0f};
    float velocityGain_{0.0f};
    float envelopeLevel_{0.0f};
};

}  // namespace daw::dsp::midi
