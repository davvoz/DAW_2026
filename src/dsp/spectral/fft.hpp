#pragma once

#include <complex>
#include <cstddef>
#include <span>

namespace daw::dsp::spectral {

void forwardFft(std::span<std::complex<float>> data);
void inverseFft(std::span<std::complex<float>> data);

[[nodiscard]] std::size_t nextPowerOfTwo(std::size_t value) noexcept;

[[nodiscard]] bool isPowerOfTwo(std::size_t value) noexcept;

}
