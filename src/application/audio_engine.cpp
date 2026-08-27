#include "application/audio_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace daw::application {

namespace {
constexpr std::size_t kCommandQueueCapacity = 64;
constexpr std::size_t kStateQueueCapacity = 64;
}  // namespace

AudioEngine::AudioEngine(std::uint32_t maxFramesPerBlock)
    : commandQueue_(kCommandQueueCapacity), stateQueue_(kStateQueueCapacity), graphEngine_(maxFramesPerBlock) {}

void AudioEngine::prepare(double sampleRate) noexcept { graphEngine_.prepare(sampleRate); }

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
                isPlaying_ = true;
            } else if constexpr (std::is_same_v<T, StopCommand>) {
                isPlaying_ = false;
            } else if constexpr (std::is_same_v<T, SetNodeParameterCommand>) {
                graphEngine_.routeParameterCommand(cmd.nodeId, cmd.parameterId, cmd.value);
            }
        },
        command);
}

void AudioEngine::publishState(float peakLevel) noexcept {
    // Lossy by design, same reasoning as Phase 2: meter data is obsolete
    // the instant a newer value exists, so blocking/allocating to
    // guarantee delivery would violate realtime-safety for no benefit.
    (void)stateQueue_.push(EngineState{playheadFrames_, peakLevel, isPlaying_});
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

    if (!isPlaying_) {
        writeSilence(outputs, numFrames);
        publishState(0.0f);
        return;
    }

    // A default-constructed TransportSnapshot is a documented placeholder,
    // not a real timeline position: AudioEngine's playheadFrames_ predates
    // Transport (Fase 8) and is not yet unified with it — that unification
    // needs a shared owner for the project TempoMap (a future
    // ProjectManager) and is deliberately out of scope for Fase 9 (Clip
    // Engine) and Fase 10 (Plugin Host) alike. See ARCHITECTURE.md Fase 9,
    // decisione 4.
    graphEngine_.processBlock(outputs, numFrames, daw::core::graph::TransportSnapshot{});

    float peak = 0.0f;
    for (float* channel : outputs) {
        for (std::uint32_t frame = 0; frame < numFrames; ++frame) {
            peak = std::max(peak, std::abs(channel[frame]));
        }
    }

    playheadFrames_ += numFrames;
    publishState(peak);
}

}  // namespace daw::application
