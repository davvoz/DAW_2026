#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace daw::dsp::warping {

struct OnsetDetectorConfig {
    std::uint32_t fftSize{1024};          // must be a power of two
    std::uint32_t hopSize{512};           // 50% overlap by default
    float thresholdMultiplier{1.5f};      // a peak must exceed local mean * this to count as an onset
    std::uint32_t medianWindowFrames{8};  // half-width, in frames, of the local adaptive-threshold window
};

// Offline (non-realtime) spectral-flux onset detector: windows the signal,
// FFTs each frame, and sums the positive differences between consecutive
// frames' magnitude spectra into a "novelty" value per frame. This is the
// standard spectral-flux approach (see ARCHITECTURE.md Fase 4, decisione
// 2) — not real-time-safe by design, it allocates and analyzes a whole
// buffer at once; runs on a background thread once file loading exists
// (Fase 9+), not the audio callback.
class OnsetDetector {
public:
    explicit OnsetDetector(OnsetDetectorConfig config = {});

    // One novelty value per analysis frame, hopSize samples apart. Exposed
    // so BpmEstimator can reuse it without re-running the FFT analysis.
    [[nodiscard]] std::vector<float> computeNoveltyFunction(std::span<const float> monoSamples,
                                                              double sampleRate) const;

    // Runs computeNoveltyFunction() then peak-picks onset times (seconds).
    [[nodiscard]] std::vector<double> detectOnsets(std::span<const float> monoSamples, double sampleRate) const;

    [[nodiscard]] const OnsetDetectorConfig& config() const noexcept { return config_; }

private:
    OnsetDetectorConfig config_;
};

}  // namespace daw::dsp::warping
