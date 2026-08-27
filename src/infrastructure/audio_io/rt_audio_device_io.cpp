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
    // RTAUDIO_SCHEDULE_REALTIME asks the OS for realtime callback-thread
    // scheduling. Without it the callback runs at normal priority and is
    // liable to be preempted under system load, silently invalidating the
    // "no glitches" real-time-safety work done everywhere else (lock-free
    // queues, no allocation, ...) — a normal-priority thread that never
    // blocks can still miss its deadline if the OS simply doesn't run it.
    options.flags = RTAUDIO_NONINTERLEAVED | RTAUDIO_SCHEDULE_REALTIME;
    options.streamName = "DAW_2026";

    unsigned int bufferFrames = config.bufferSizeFrames;
    const RtAudioErrorType result = device_->openStream(
        &outputParameters, /*inputParameters=*/nullptr, RTAUDIO_FLOAT32,
        static_cast<unsigned int>(config.sampleRate), &bufferFrames, &RtAudioDeviceIO::rtCallback,
        /*userData=*/this, &options);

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
    // stopStream()/closeStream() join RtAudio's internal callback thread
    // before returning, which is what makes it safe to mutate callback_ and
    // numOutputChannels_ afterwards without synchronization: no callback can
    // be in flight once this call returns. That join is the only memory
    // barrier between this thread and the audio thread for those fields —
    // do not reorder these two calls after the mutations below.
    device_->stopStream();
    device_->closeStream();
    callback_ = nullptr;
    open_ = false;
}

bool RtAudioDeviceIO::isOpen() const noexcept { return open_; }

std::string RtAudioDeviceIO::lastErrorMessage() const { return lastError_; }

int RtAudioDeviceIO::rtCallback(void* outputBuffer, void* /*inputBuffer*/, unsigned int numFrames,
                                 double /*streamTime*/, unsigned int /*status*/, void* userData) {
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

}  // namespace daw::infrastructure::audio_io
