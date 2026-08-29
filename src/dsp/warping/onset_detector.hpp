#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace daw::dsp::warping {

struct OnsetDetectorConfig {
    std::uint32_t fftSize{1024};
    std::uint32_t hopSize{512};
    float thresholdMultiplier{1.5f};
    std::uint32_t medianWindowFrames{8};
};

class OnsetDetector {
public:
    explicit OnsetDetector(OnsetDetectorConfig config = {});

    [[nodiscard]] std::vector<float> computeNoveltyFunction(std::span<const float> monoSamples,
                                                              double sampleRate) const;

    [[nodiscard]] std::vector<double> detectOnsets(std::span<const float> monoSamples, double sampleRate) const;

    [[nodiscard]] const OnsetDetectorConfig& config() const noexcept { return config_; }

private:
    OnsetDetectorConfig config_;
};

}
