#include "infrastructure/audio_io/rt_audio_device_io.hpp"

#include <RtAudio.h>

#include <cstring>

namespace daw::infrastructure::audio_io {

using daw::core::audio_io::AudioDeviceInfo;
using daw::core::audio_io::IAudioCallback;
using daw::core::audio_io::StreamConfig;

RtAudioDeviceIO::RtAudioDeviceIO() : device_(std::make_unique<RtAudio>()) {}

RtAudioDeviceIO::~RtAudioDeviceIO() {
    if (open_) {
        close();
    }
}

std::vector<AudioDeviceInfo> RtAudioDeviceIO::enumerateDevices() const {
    std::vector<AudioDeviceInfo> result;
    for (const unsigned int id : device_->getDeviceIds()) {
        const RtAudio::DeviceInfo info = device_->getDeviceInfo(id);
        result.push_back(AudioDeviceInfo{
            .id = id,
            .name = info.name,
            .maxInputChannels = info.inputChannels,
            .maxOutputChannels = info.outputChannels,
            .preferredSampleRate = static_cast<double>(info.preferredSampleRate),
            .isDefaultOutput = info.isDefaultOutput,
            .isDefaultInput = info.isDefaultInput,
        });
    }
    return result;
}

bool RtAudioDeviceIO::open(const StreamConfig& config, IAudioCallback& callback) {
    if (open_) {
        lastError_ = "stream already open";
        return false;
    }

    RtAudio::StreamParameters outputParameters;
    outputParameters.deviceId = config.outputDeviceId;
    outputParameters.nChannels = config.numOutputChannels;
    outputParameters.firstChannel = 0;

    RtAudio::StreamOptions options;

    options.flags = RTAUDIO_NONINTERLEAVED | RTAUDIO_SCHEDULE_REALTIME;
    options.streamName = "DAW_2026";

    unsigned int bufferFrames = config.bufferSizeFrames;
    const RtAudioErrorType result = device_->openStream(
        &outputParameters, nullptr, RTAUDIO_FLOAT32,
        static_cast<unsigned int>(config.sampleRate), &bufferFrames, &RtAudioDeviceIO::rtCallback,
        this, &options);

    if (result != RTAUDIO_NO_ERROR) {
        lastError_ = device_->getErrorText();
        return false;
    }

    callback_ = &callback;
    numOutputChannels_ = config.numOutputChannels;
    outputChannelPointers_.assign(numOutputChannels_, nullptr);

    if (device_->startStream() != RTAUDIO_NO_ERROR) {
        lastError_ = device_->getErrorText();
        device_->closeStream();
        callback_ = nullptr;
        return false;
    }

    open_ = true;
    return true;
}

void RtAudioDeviceIO::close() {
    if (!open_) {
        return;
    }

    device_->stopStream();
    device_->closeStream();
    callback_ = nullptr;
    open_ = false;
}

bool RtAudioDeviceIO::isOpen() const noexcept { return open_; }

std::string RtAudioDeviceIO::lastErrorMessage() const { return lastError_; }

int RtAudioDeviceIO::rtCallback(void* outputBuffer, void* , unsigned int numFrames,
                                 double , unsigned int , void* userData) {
    auto* self = static_cast<RtAudioDeviceIO*>(userData);
    self->handleAudioBlock(static_cast<float*>(outputBuffer), numFrames);
    return 0;
}

void RtAudioDeviceIO::handleAudioBlock(float* outputBuffer, unsigned int numFrames) noexcept {
    if (callback_ == nullptr) {
        std::memset(outputBuffer, 0, static_cast<std::size_t>(numOutputChannels_) * numFrames * sizeof(float));
        return;
    }

    for (std::uint32_t channel = 0; channel < numOutputChannels_; ++channel) {
        outputChannelPointers_[channel] = outputBuffer + (static_cast<std::size_t>(channel) * numFrames);
    }

    callback_->onAudioBlock(std::span<float* const>(outputChannelPointers_.data(), numOutputChannels_), numFrames);
}

}
