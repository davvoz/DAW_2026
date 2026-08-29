#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "core/warping/warp_mode.hpp"

namespace daw::dsp::timestretch {

struct TimeStretchParameters {
    double stretchRatio{1.0};
    double pitchShiftSemitones{0.0};
};

using TimeStretchMode = daw::core::warping::WarpMode;

class ITimeStretchAlgorithm {
public:
    virtual ~ITimeStretchAlgorithm() = default;

    virtual void prepare(double sampleRate, std::uint32_t numChannels, TimeStretchMode mode) = 0;
    virtual void setParameters(const TimeStretchParameters& parameters) = 0;

    [[nodiscard]] virtual std::size_t inputLatency() const noexcept = 0;
    [[nodiscard]] virtual std::size_t outputLatency() const noexcept = 0;

    [[nodiscard]] virtual std::size_t intervalFrames() const noexcept = 0;

    [[nodiscard]] virtual std::size_t seekFrames(double playbackRatio) const noexcept = 0;

    virtual void seek(std::span<const float* const> inputChannels, std::size_t seekFrames) = 0;

    virtual std::size_t process(std::span<const float* const> inputChannels, std::size_t inputFrames,
                                 std::span<float* const> outputChannels, std::size_t outputFrames) = 0;

    virtual std::size_t finish(std::span<float* const> outputChannels, std::size_t outputFrames) = 0;

    virtual void reset() = 0;
};

}
