#pragma once

#include <span>

namespace daw::dsp::looping {

// Blends `tail` (the samples immediately before a loop point) into `head`
// (the samples immediately after it) using an equal-power curve — same law
// as PanNode (Fase 3) and standard practice for avoiding an audible click
// at a loop seam — writing the result into `output`. `tail`, `head`, and
// `output` must all have the same length; behavior is undefined otherwise
// (an internal precondition between caller-controlled buffers, same
// treatment as the FFT's power-of-two precondition, Fase 4).
//
// Not realtime-safe by convention with the rest of this layer (Fase 4/5):
// applied once, offline, to a buffer already loaded in memory (Fase 9+),
// not per-block in the audio callback.
void applyEqualPowerCrossfade(std::span<const float> tail, std::span<const float> head, std::span<float> output);

}  // namespace daw::dsp::looping
