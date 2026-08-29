#pragma once

#include <memory>
#include <string>

#include "core/audio_io/i_audio_device_io.hpp"

class RtAudio;

namespace daw::infrastructure::audio_io {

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

    void handleAudioBlock(float* outputBuffer, unsigned int numFrames) noexcept;

    std::unique_ptr<RtAudio> device_;
    daw::core::audio_io::IAudioCallback* callback_{nullptr};
    std::vector<float*> outputChannelPointers_;
    std::uint32_t numOutputChannels_{0};
    std::string lastError_;
    bool open_{false};
};

}
