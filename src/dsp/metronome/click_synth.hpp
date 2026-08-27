#pragma once

#include <span>

namespace daw::dsp::metronome {

// Fills `output` with an exponentially-decaying sine burst: a metronome
// click. `accent` selects the traditional higher-pitched downbeat click
// (~1567 Hz) versus the regular beat click (~1046 Hz), matching Ableton
// Live's default metronome tones. Computed sample-by-sample from a closed
// -form envelope with no lookup tables or buffering — no allocation, no
// external state — so unlike the offline-only Fase 4 analysis DSP
// (OnsetDetector, BpmEstimator, applyEqualPowerCrossfade), this is safe to
// call directly from a real-time audio callback once a graph node exists to
// host it (Fase 8+). No-op if `output` is empty or `sampleRate` <= 0.
void synthesizeClick(std::span<float> output, double sampleRate, bool accent) noexcept;

}  // namespace daw::dsp::metronome
