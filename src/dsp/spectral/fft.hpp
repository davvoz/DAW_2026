#pragma once

#include <complex>
#include <cstddef>
#include <span>

namespace daw::dsp::spectral {

// In-place radix-2 Cooley-Tukey FFT/IFFT. `data.size()` must be a power of
// two (see nextPowerOfTwo()) — behavior is undefined otherwise, since the
// bit-reversal permutation relies on it. Not realtime-safe and not
// intended to be: offline analysis only (Fase 4 onset/BPM detection, and
// the Fase 5 phase vocoder).
void forwardFft(std::span<std::complex<float>> data);
void inverseFft(std::span<std::complex<float>> data);

// Smallest power of two >= value (value must be > 0).
[[nodiscard]] std::size_t nextPowerOfTwo(std::size_t value) noexcept;

[[nodiscard]] bool isPowerOfTwo(std::size_t value) noexcept;

}  // namespace daw::dsp::spectral
