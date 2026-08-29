#include "application/audio_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace daw::application {

namespace {
constexpr std::size_t kCommandQueueCapacity = 64;
constexpr std::size_t kStateQueueCapacity = 64;
}

AudioEngine::AudioEngine(std::uint32_t maxFramesPerBlock)
    : commandQueue_(kCommandQueueCapacity), stateQueue_(kStateQueueCapacity), graphEngine_(maxFramesPerBlock) {}

void AudioEngine::prepare(double sampleRate) noexcept {
    sampleRate_ = sampleRate;
    graphEngine_.prepare(sampleRate);
}

bool AudioEngine::postCommand(EngineCommand command) { return commandQueue_.push(std::move(command)); }

std::optional<EngineState> AudioEngine::latestState() {
    std::optional<EngineState> latest;
    while (const auto popped = stateQueue_.pop()) {
        latest = popped;
    }
    return latest;
}

void AudioEngine::applyCommand(const EngineCommand& command) noexcept {
    std::visit(
        [this](const auto& cmd) noexcept {
            using T = std::decay_t<decltype(cmd)>;
            if constexpr (std::is_same_v<T, PlayCommand>) {
                transport_.play();
            } else if constexpr (std::is_same_v<T, StopCommand>) {
                transport_.stop();
            } else if constexpr (std::is_same_v<T, SeekCommand>) {
                transport_.seekToSeconds(cmd.positionSeconds);
            } else if constexpr (std::is_same_v<T, SetNodeParameterCommand>) {
                graphEngine_.routeParameterCommand(cmd.nodeId, cmd.parameterId, cmd.value);
            } else if constexpr (std::is_same_v<T, SetLoopEnabledCommand>) {
                transport_.setLoopEnabled(cmd.enabled);
            } else if constexpr (std::is_same_v<T, SetLoopRegionCommand>) {
                transport_.setLoopRegion(daw::core::looping::LoopRegion{
                    cmd.startSeconds, cmd.endSeconds, daw::core::looping::LoopSyncMode::FreeSync});
            }
        },
        command);
}

void AudioEngine::publishState(float peakLevel) noexcept {

    const auto playheadFrames =
        static_cast<std::uint64_t>(std::llround(transport_.positionSeconds() * sampleRate_));

    (void)stateQueue_.push(
        EngineState{playheadFrames, peakLevel, transport_.state() == daw::core::transport::TransportState::Playing});
}

void AudioEngine::writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept {
    for (float* channel : outputs) {
        std::memset(channel, 0, static_cast<std::size_t>(numFrames) * sizeof(float));
    }
}

void AudioEngine::onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept {
    while (const auto command = commandQueue_.pop()) {
        applyCommand(*command);
    }

    if (transport_.state() != daw::core::transport::TransportState::Playing) {
        writeSilence(outputs, numFrames);
        publishState(0.0f);
        return;
    }

    const auto advanceResult = transport_.advance(numFrames, sampleRate_, tempoMap_);
    daw::core::graph::TransportSnapshot transportSnapshot;
    transportSnapshot.positionSeconds = advanceResult.windowStartSeconds;

    transportSnapshot.positionQuarterNotes = tempoMap_.secondsToBeat(advanceResult.windowStartSeconds);
    transportSnapshot.musicalPositionValid = true;
    transportSnapshot.tempoBpm = tempoMap_.bpmAtBeat(transportSnapshot.positionQuarterNotes);
    transportSnapshot.tempoValid = true;

    const auto signature = timeSignatureMap_.signatureAtBeat(transportSnapshot.positionQuarterNotes);
    transportSnapshot.timeSigNumerator = signature.numerator;
    transportSnapshot.timeSigDenominator = signature.denominator;
    transportSnapshot.timeSigValid = true;
    graphEngine_.processBlock(outputs, numFrames, transportSnapshot);

    float peak = 0.0f;
    for (float* channel : outputs) {
        for (std::uint32_t frame = 0; frame < numFrames; ++frame) {
            peak = std::max(peak, std::abs(channel[frame]));
        }
    }

    publishState(peak);
}

}
