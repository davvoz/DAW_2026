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
    // playheadFrames is derived from transport_.positionSeconds() rather
    // than kept as an independent counter, so there is exactly one source
    // of truth for "where is the playhead" — the same reasoning that made
    // GraphEngine own topological sort instead of AudioEngine keeping a
    // second copy (Fase 3).
    const auto playheadFrames =
        static_cast<std::uint64_t>(std::llround(transport_.positionSeconds() * sampleRate_));
    // Lossy by design, same reasoning as Phase 2: meter data is obsolete
    // the instant a newer value exists, so blocking/allocating to
    // guarantee delivery would violate realtime-safety for no benefit.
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

    // advance() is a no-op (zero-length window at the current position)
    // unless state() == Playing — already guaranteed true here — and is
    // itself realtime-safe (Fase 8). windowStartSeconds, not
    // windowEndSeconds, is this block's position: every node processing
    // this block should see where the block *begins*, matching the same
    // convention the manual-playhead GUI controllers already used before
    // this increment (read the playhead, then advance it).
    const auto advanceResult = transport_.advance(numFrames, sampleRate_, tempoMap_);
    daw::core::graph::TransportSnapshot transportSnapshot;
    transportSnapshot.positionSeconds = advanceResult.windowStartSeconds;
    // Musical position, derived from the same tempoMap_ (not a second,
    // independently-tracked beat counter — same "one source of truth"
    // reasoning as playheadFrames in publishState() below). Before this,
    // MidiClipPlayerNode never saw a valid musicalPositionValid/tempoValid
    // pair through a real AudioEngine, so it always fell back to its own
    // free-running sample counter (see its own class comment) — disconnected
    // from Transport::stop()'s reset-to-zero and from any other track's
    // real project-time position, exactly the gap a shared multi-track
    // Project (post-Fase 14, "Arrangement view unificata") cannot tolerate.
    transportSnapshot.positionQuarterNotes = tempoMap_.secondsToBeat(advanceResult.windowStartSeconds);
    transportSnapshot.musicalPositionValid = true;
    transportSnapshot.tempoBpm = tempoMap_.bpmAtBeat(transportSnapshot.positionQuarterNotes);
    transportSnapshot.tempoValid = true;

    // Same reasoning as tempoBpm above, from the sibling timeSignatureMap_
    // container: before this, TransportSnapshot::timeSigValid was always
    // false, so the one real downstream reader (vst3_plugin_instance.cpp's
    // ProcessContext::timeSigNumerator/Denominator) never received it — a
    // hosted plugin always saw "no time signature" regardless of what the
    // project actually used.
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

}  // namespace daw::application
