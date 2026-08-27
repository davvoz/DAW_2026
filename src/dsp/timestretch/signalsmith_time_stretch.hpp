#pragma once

#include <memory>

#include "dsp/timestretch/i_time_stretch_algorithm.hpp"

namespace daw::dsp::timestretch {

// Default ITimeStretchAlgorithm implementation, backed by the Signalsmith
// Stretch library (MIT, header-only) — see ARCHITECTURE.md Fase 5. The
// pimpl below keeps <signalsmith-stretch/signalsmith-stretch.h> out of this
// header entirely: the same isolation principle already applied to RtAudio
// in RtAudioDeviceIO (Fase 1) — this is the only translation unit that
// needs to know the library exists.
class SignalsmithTimeStretch final : public ITimeStretchAlgorithm {
public:
    SignalsmithTimeStretch();
    ~SignalsmithTimeStretch() override;

    SignalsmithTimeStretch(const SignalsmithTimeStretch&) = delete;
    SignalsmithTimeStretch& operator=(const SignalsmithTimeStretch&) = delete;
    SignalsmithTimeStretch(SignalsmithTimeStretch&&) noexcept;
    SignalsmithTimeStretch& operator=(SignalsmithTimeStretch&&) noexcept;

    void prepare(double sampleRate, std::uint32_t numChannels, TimeStretchMode mode) override;
    void setParameters(const TimeStretchParameters& parameters) override;
    [[nodiscard]] std::size_t inputLatency() const noexcept override;
    [[nodiscard]] std::size_t outputLatency() const noexcept override;
    [[nodiscard]] std::size_t intervalFrames() const noexcept override;
    [[nodiscard]] std::size_t seekFrames(double playbackRatio) const noexcept override;
    void seek(std::span<const float* const> inputChannels, std::size_t seekFrames) override;
    std::size_t process(std::span<const float* const> inputChannels, std::size_t inputFrames,
                         std::span<float* const> outputChannels, std::size_t outputFrames) override;
    std::size_t finish(std::span<float* const> outputChannels, std::size_t outputFrames) override;
    void reset() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace daw::dsp::timestretch
