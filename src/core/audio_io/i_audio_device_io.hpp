#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace daw::core::audio_io {

struct AudioDeviceInfo {
    std::uint32_t id{};
    std::string name;
    std::uint32_t maxInputChannels{0};
    std::uint32_t maxOutputChannels{0};
    double preferredSampleRate{0.0};
    bool isDefaultOutput{false};
    bool isDefaultInput{false};
};

struct StreamConfig {
    std::uint32_t outputDeviceId{0};
    std::uint32_t numOutputChannels{2};
    double sampleRate{48000.0};
    std::uint32_t bufferSizeFrames{256};
};

class IAudioCallback {
public:
    virtual ~IAudioCallback() = default;

    virtual void onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept = 0;
};

class IAudioDeviceIO {
public:
    virtual ~IAudioDeviceIO() = default;

    [[nodiscard]] virtual std::vector<AudioDeviceInfo> enumerateDevices() const = 0;

    [[nodiscard]] virtual bool open(const StreamConfig& config, IAudioCallback& callback) = 0;

    virtual void close() = 0;
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;
    [[nodiscard]] virtual std::string lastErrorMessage() const = 0;
};

}
