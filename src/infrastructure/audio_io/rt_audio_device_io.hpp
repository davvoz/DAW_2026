#pragma once

#include <memory>
#include <string>

#include "core/audio_io/i_audio_device_io.hpp"

class RtAudio;  // keep RtAudio.h out of this header

namespace daw::infrastructure::audio_io {

// RtAudio-backed adapter for daw::core::audio_io::IAudioDeviceIO. This is
// the only place in the codebase that includes <RtAudio.h> or knows RtAudio
// exists — swapping the backend (e.g. a future direct-WASAPI adapter for
// lower latency) means writing a new class next to this one, not touching
// Core or Application.
class RtAudioDeviceIO final : public daw::core::audio_io::IAudioDeviceIO {
public:
    RtAudioDeviceIO();
    ~RtAudioDeviceIO() override;

    RtAudioDeviceIO(const RtAudioDeviceIO&) = delete;
    RtAudioDeviceIO& operator=(const RtAudioDeviceIO&) = delete;
    RtAudioDeviceIO(RtAudioDeviceIO&&) = delete;
    RtAudioDeviceIO& operator=(RtAudioDeviceIO&&) = delete;

    [[nodiscard]] std::vector<daw::core::audio_io::AudioDeviceInfo> enumerateDevices() const override;
    [[nodiscard]] bool open(const daw::core::audio_io::StreamConfig& config,
                             daw::core::audio_io::IAudioCallback& callback) override;
    void close() override;
    [[nodiscard]] bool isOpen() const noexcept override;
    [[nodiscard]] std::string lastErrorMessage() const override;

private:
    static int rtCallback(void* outputBuffer, void* inputBuffer, unsigned int numFrames, double streamTime,
                           unsigned int status, void* userData);

    // Runs on the audio thread: builds the per-channel pointer view over
    // RtAudio's non-interleaved buffer (pointer arithmetic only, no
    // allocation) and forwards it to the registered IAudioCallback.
    void handleAudioBlock(float* outputBuffer, unsigned int numFrames) noexcept;

    std::unique_ptr<RtAudio> device_;
    daw::core::audio_io::IAudioCallback* callback_{nullptr};
    std::vector<float*> outputChannelPointers_;
    std::uint32_t numOutputChannels_{0};
    std::string lastError_;
    bool open_{false};
};

}  // namespace daw::infrastructure::audio_io
