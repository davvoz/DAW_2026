#include "dsp/timestretch/signalsmith_time_stretch.hpp"

#include <algorithm>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <signalsmith-stretch/signalsmith-stretch.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace daw::dsp::timestretch {

struct SignalsmithTimeStretch::Impl {
    signalsmith::stretch::SignalsmithStretch<float> stretch;
};

SignalsmithTimeStretch::SignalsmithTimeStretch() : impl_(std::make_unique<Impl>()) {}
SignalsmithTimeStretch::~SignalsmithTimeStretch() = default;
SignalsmithTimeStretch::SignalsmithTimeStretch(SignalsmithTimeStretch&&) noexcept = default;
SignalsmithTimeStretch& SignalsmithTimeStretch::operator=(SignalsmithTimeStretch&&) noexcept = default;

namespace {

struct BlockConfig {
    double blockSeconds;
    double intervalSeconds;
};

BlockConfig blockConfigFor(TimeStretchMode mode) {
    switch (mode) {
        case TimeStretchMode::Beats:
            return {0.06, 0.015};
        case TimeStretchMode::Tones:
            return {0.18, 0.045};
        case TimeStretchMode::Texture:
            return {0.24, 0.060};
        case TimeStretchMode::Complex:
        case TimeStretchMode::ComplexPro:
            return {0.12, 0.030};
    }
    return {0.12, 0.030};
}

}

void SignalsmithTimeStretch::prepare(double sampleRate, std::uint32_t numChannels, TimeStretchMode mode) {
    const BlockConfig config = blockConfigFor(mode);
    impl_->stretch.configure(static_cast<int>(numChannels), static_cast<int>(sampleRate * config.blockSeconds),
                              static_cast<int>(sampleRate * config.intervalSeconds));
    impl_->stretch.setFormantFactor(1.0f, mode == TimeStretchMode::ComplexPro);
}

void SignalsmithTimeStretch::setParameters(const TimeStretchParameters& parameters) {

    impl_->stretch.setTransposeSemitones(static_cast<float>(parameters.pitchShiftSemitones));
}

std::size_t SignalsmithTimeStretch::inputLatency() const noexcept {
    return static_cast<std::size_t>(std::max(0, impl_->stretch.inputLatency()));
}

std::size_t SignalsmithTimeStretch::outputLatency() const noexcept {
    return static_cast<std::size_t>(std::max(0, impl_->stretch.outputLatency()));
}

std::size_t SignalsmithTimeStretch::intervalFrames() const noexcept {
    return static_cast<std::size_t>(std::max(0, impl_->stretch.intervalSamples()));
}

std::size_t SignalsmithTimeStretch::seekFrames(double playbackRatio) const noexcept {
    return static_cast<std::size_t>(
        std::max(0, impl_->stretch.outputSeekLength(static_cast<float>(playbackRatio))));
}

void SignalsmithTimeStretch::seek(std::span<const float* const> inputChannels, std::size_t seekFrames) {

    impl_->stretch.outputSeek(inputChannels.data(), static_cast<int>(seekFrames));
}

std::size_t SignalsmithTimeStretch::process(std::span<const float* const> inputChannels, std::size_t inputFrames,
                                             std::span<float* const> outputChannels, std::size_t outputFrames) {
    if (outputFrames == 0) {
        return 0;
    }

    impl_->stretch.process(inputChannels.data(), static_cast<int>(inputFrames), outputChannels.data(),
                            static_cast<int>(outputFrames));
    return outputFrames;
}

std::size_t SignalsmithTimeStretch::finish(std::span<float* const> outputChannels, std::size_t outputFrames) {
    if (outputFrames == 0) {
        return 0;
    }
    impl_->stretch.flush(outputChannels.data(), static_cast<int>(outputFrames));
    return outputFrames;
}

void SignalsmithTimeStretch::reset() { impl_->stretch.reset(); }

}
