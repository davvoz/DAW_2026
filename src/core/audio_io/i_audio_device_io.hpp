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

// Invoked on the real-time audio thread by the adapter. Implementations must
// not allocate, lock, throw, or perform blocking I/O — that contract is why
// this is a plain virtual call (like IAudioGraphNode) rather than
// std::function, and why the method is noexcept.
class IAudioCallback {
public:
    virtual ~IAudioCallback() = default;

    // `outputs[c]` points to `numFrames` contiguous samples for channel `c`.
    // The buffers are only valid for the duration of the call.
    virtual void onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept = 0;
};

// Port for real-time audio device output. Core and Application depend only
// on this interface; concrete backends (RtAudio today, WASAPI/CoreAudio
// direct in the future) live in infrastructure/audio_io and implement it.
// Input capture is intentionally out of scope until Phase 2 needs it — this
// phase only has to prove the device-open/callback/device-close plumbing.
class IAudioDeviceIO {
public:
    virtual ~IAudioDeviceIO() = default;

    // Not realtime-safe: touches the OS audio subsystem.
    [[nodiscard]] virtual std::vector<AudioDeviceInfo> enumerateDevices() const = 0;

    // `callback` is not owned: the caller must keep it alive until close()
    // returns. Returns false (and leaves the device closed) if the stream
    // could not be opened — a missing/unavailable audio device is an
    // expected condition (headless CI, offline rendering hosts), not a
    // fatal error; callers must handle it without crashing.
    [[nodiscard]] virtual bool open(const StreamConfig& config, IAudioCallback& callback) = 0;

    virtual void close() = 0;
    [[nodiscard]] virtual bool isOpen() const noexcept = 0;
    [[nodiscard]] virtual std::string lastErrorMessage() const = 0;
};

}  // namespace daw::core::audio_io
