#include "dsp/warping/onset_detector.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "dsp/spectral/fft.hpp"

namespace daw::dsp::warping {

OnsetDetector::OnsetDetector(OnsetDetectorConfig config) : config_(config) {}

std::vector<float> OnsetDetector::computeNoveltyFunction(std::span<const float> monoSamples,
                                                           double /*sampleRate*/) const {
    const std::uint32_t fftSize = config_.fftSize;
    const std::uint32_t hop = config_.hopSize;
    if (monoSamples.empty() || fftSize == 0 || hop == 0) {
        return {};
    }

    std::vector<float> window(fftSize);
    for (std::uint32_t i = 0; i < fftSize; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / (fftSize > 1 ? fftSize - 1 : 1);
        window[i] = static_cast<float>(0.5 - 0.5 * std::cos(angle));
    }

    const std::size_t numFrames = (monoSamples.size() + hop - 1) / hop;
    std::vector<float> novelty;
    novelty.reserve(numFrames);

    const std::size_t numBins = fftSize / 2 + 1;
    std::vector<float> previousMagnitude(numBins, 0.0f);
    std::vector<std::complex<float>> buffer(fftSize);

    for (std::size_t frame = 0; frame < numFrames; ++frame) {
        const std::size_t start = frame * hop;
        for (std::uint32_t i = 0; i < fftSize; ++i) {
            const std::size_t sampleIndex = start + i;
            const float sample = sampleIndex < monoSamples.size() ? monoSamples[sampleIndex] : 0.0f;
            buffer[i] = std::complex<float>(sample * window[i], 0.0f);
        }

        daw::dsp::spectral::forwardFft(buffer);

        float flux = 0.0f;
        for (std::size_t bin = 0; bin < numBins; ++bin) {
            const float magnitude = std::abs(buffer[bin]);
            const float diff = magnitude - previousMagnitude[bin];
            if (diff > 0.0f) {
                flux += diff;
            }
            previousMagnitude[bin] = magnitude;
        }
        novelty.push_back(flux);
    }

    return novelty;
}

std::vector<double> OnsetDetector::detectOnsets(std::span<const float> monoSamples, double sampleRate) const {
    const auto novelty = computeNoveltyFunction(monoSamples, sampleRate);
    std::vector<double> onsets;
    if (novelty.size() < 3) {
        return onsets;
    }

    const auto halfWindow = static_cast<std::size_t>(config_.medianWindowFrames);
    for (std::size_t i = 1; i + 1 < novelty.size(); ++i) {
        // Strict local maximum: skips flat plateaus rather than risk
        // double-counting them, and skips monotonic runs entirely.
        if (novelty[i] <= novelty[i - 1] || novelty[i] <= novelty[i + 1]) {
            continue;
        }

        const std::size_t lo = i >= halfWindow ? i - halfWindow : 0;
        const std::size_t hi = std::min(novelty.size(), i + halfWindow + 1);
        float sum = 0.0f;
        for (std::size_t k = lo; k < hi; ++k) {
            sum += novelty[k];
        }
        const float localMean = sum / static_cast<float>(hi - lo);

        if (novelty[i] > localMean * config_.thresholdMultiplier && novelty[i] > 1e-6f) {
            onsets.push_back(static_cast<double>(i) * static_cast<double>(config_.hopSize) / sampleRate);
        }
    }
    return onsets;
}

}  // namespace daw::dsp::warping
