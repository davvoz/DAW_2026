#include "dsp/warping/bpm_estimator.hpp"

#include <algorithm>
#include <limits>

namespace daw::dsp::warping {

BpmEstimator::BpmEstimator(BpmEstimatorConfig config) : config_(config) {}

std::optional<double> BpmEstimator::estimateBpm(std::span<const float> noveltyFunction, double sampleRate,
                                                  std::uint32_t hopSize) const {
    if (noveltyFunction.size() < 2 || hopSize == 0 || sampleRate <= 0.0) {
        return std::nullopt;
    }

    const double frameRate = sampleRate / static_cast<double>(hopSize);
    const auto minLag = static_cast<std::size_t>(std::max(1.0, frameRate * 60.0 / config_.maxBpm));
    const auto maxLagWanted = static_cast<std::size_t>(frameRate * 60.0 / config_.minBpm);

    if (minLag >= noveltyFunction.size()) {
        return std::nullopt;  // too short to contain even one period at maxBpm
    }
    const std::size_t maxLag = std::min(maxLagWanted, noveltyFunction.size() - 1);
    if (maxLag <= minLag) {
        return std::nullopt;
    }

    double mean = 0.0;
    for (float v : noveltyFunction) {
        mean += v;
    }
    mean /= static_cast<double>(noveltyFunction.size());

    // Deliberately NOT normalized by the number of overlapping samples at
    // each lag: for a signal with strong regular periodicity at the true
    // period T, every integer multiple of T (2T, 3T, ...) is also
    // technically periodic, so a *normalized* autocorrelation can score
    // multiples of T just as high as T itself — the classic octave-error
    // trap. Leaving the raw (unnormalized) sum means shorter lags have
    // more overlapping sample pairs contributing, which naturally biases
    // the result toward the fundamental period instead of its multiples.
    std::size_t bestLag = minLag;
    double bestScore = -std::numeric_limits<double>::infinity();
    for (std::size_t lag = minLag; lag <= maxLag; ++lag) {
        double sum = 0.0;
        const std::size_t count = noveltyFunction.size() - lag;
        for (std::size_t i = 0; i < count; ++i) {
            sum += (static_cast<double>(noveltyFunction[i]) - mean) * (static_cast<double>(noveltyFunction[i + lag]) - mean);
        }
        if (sum > bestScore) {
            bestScore = sum;
            bestLag = lag;
        }
    }

    return 60.0 * frameRate / static_cast<double>(bestLag);
}

}  // namespace daw::dsp::warping
