#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace daw::dsp::warping {

struct BpmEstimatorConfig {
    double minBpm{60.0};
    double maxBpm{200.0};
};

class BpmEstimator {
public:
    explicit BpmEstimator(BpmEstimatorConfig config = {});

    [[nodiscard]] std::optional<double> estimateBpm(std::span<const float> noveltyFunction, double sampleRate,
                                                      std::uint32_t hopSize) const;

private:
    BpmEstimatorConfig config_;
};

}
