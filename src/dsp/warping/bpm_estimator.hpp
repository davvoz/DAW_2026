#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace daw::dsp::warping {

struct BpmEstimatorConfig {
    double minBpm{60.0};
    double maxBpm{200.0};
};

// Offline (non-realtime) tempo estimator: autocorrelates the novelty
// function produced by OnsetDetector::computeNoveltyFunction() over the
// configured BPM range and returns the tempo whose period best explains
// the signal's periodicity (see ARCHITECTURE.md Fase 4, decisione 3).
//
// Known limitation, stated rather than hidden: like every autocorrelation-
// based tempo estimator, this is inherently prone to octave errors
// (reporting half or double the actual tempo) on signals where the
// sub-beat or the two-bar phrase is also strongly periodic. No algorithm
// in this family solves that without extra information; the intended
// mitigation is user correction in the GUI (tap tempo / BPM field, Fase
// 14), not additional complexity here.
class BpmEstimator {
public:
    explicit BpmEstimator(BpmEstimatorConfig config = {});

    // Returns std::nullopt if `noveltyFunction` is too short to contain
    // even one period at maxBpm.
    [[nodiscard]] std::optional<double> estimateBpm(std::span<const float> noveltyFunction, double sampleRate,
                                                      std::uint32_t hopSize) const;

private:
    BpmEstimatorConfig config_;
};

}  // namespace daw::dsp::warping
