#include "dsp/spectral/fft.hpp"

#include <cmath>
#include <numbers>
#include <utility>

namespace daw::dsp::spectral {

bool isPowerOfTwo(std::size_t value) noexcept { return value != 0 && (value & (value - 1)) == 0; }

std::size_t nextPowerOfTwo(std::size_t value) noexcept {
    std::size_t power = 1;
    while (power < value) {
        power *= 2;
    }
    return power;
}

namespace {

void bitReversalPermute(std::span<std::complex<float>> data) {
    const std::size_t n = data.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(data[i], data[j]);
        }
    }
}

void fftImpl(std::span<std::complex<float>> data, bool inverse) {
    const std::size_t n = data.size();
    if (n <= 1) {
        return;
    }

    bitReversalPermute(data);

    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = (inverse ? 2.0 : -2.0) * std::numbers::pi / static_cast<double>(len);
        const std::complex<float> stepFactor(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)));
        for (std::size_t start = 0; start < n; start += len) {
            std::complex<float> twiddle(1.0f, 0.0f);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> even = data[start + k];
                const std::complex<float> odd = data[start + k + len / 2] * twiddle;
                data[start + k] = even + odd;
                data[start + k + len / 2] = even - odd;
                twiddle *= stepFactor;
            }
        }
    }

    if (inverse) {
        for (auto& sample : data) {
            sample /= static_cast<float>(n);
        }
    }
}

}  // namespace

void forwardFft(std::span<std::complex<float>> data) { fftImpl(data, false); }
void inverseFft(std::span<std::complex<float>> data) { fftImpl(data, true); }

}  // namespace daw::dsp::spectral
