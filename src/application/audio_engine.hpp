#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "application/graph_engine.hpp"
#include "core/audio_io/i_audio_device_io.hpp"
#include "core/graph/node_id.hpp"
#include "infrastructure/threading/spsc_ring_buffer.hpp"

namespace daw::application {

struct PlayCommand {};
struct StopCommand {};
struct SetNodeParameterCommand {
    daw::core::graph::NodeId nodeId{};
    daw::core::graph::NodeParameterId parameterId{};
    float value{0.0f};
};

using EngineCommand = std::variant<PlayCommand, StopCommand, SetNodeParameterCommand>;

struct EngineState {
    std::uint64_t playheadFrames{0};
    float peakLevel{0.0f};
    bool isPlaying{false};
};

// Transport + IO glue: owns the lock-free command/state queues and the
// GraphEngine that does the actual audio processing (Phase 3). AudioEngine
// itself knows nothing about topological sort or buffer pooling — that's
// GraphEngine's single responsibility — and GraphEngine knows nothing about
// commands, state reporting, or IAudioDeviceIO. Before Phase 3 this class
// synthesized a sine wave inline; that responsibility has moved entirely
// into the graph (an OscillatorSourceNode, see core/graph/nodes/), which is
// exactly the substitution flagged as pending in the Phase 2 review.
class AudioEngine final : public daw::core::audio_io::IAudioCallback {
public:
    explicit AudioEngine(std::uint32_t maxFramesPerBlock);

    // Setup-phase only: build the graph through graph(), then call
    // prepare(), then open the audio stream. Never call concurrently with
    // onAudioBlock().
    [[nodiscard]] GraphEngine& graph() noexcept { return graphEngine_; }
    void prepare(double sampleRate) noexcept;

    // Controlling-thread-only (e.g. GUI/main thread). Never blocks. Returns
    // false if the command queue is full.
    [[nodiscard]] bool postCommand(EngineCommand command);

    // Controlling-thread-only. Drains every state update published so far
    // and returns only the latest one (or std::nullopt if none arrived
    // since the last call).
    [[nodiscard]] std::optional<EngineState> latestState();

    // Realtime-safe: no allocation, no lock.
    void onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept override;

private:
    void applyCommand(const EngineCommand& command) noexcept;
    void publishState(float peakLevel) noexcept;
    void writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept;

    daw::infrastructure::threading::SpscRingBuffer<EngineCommand> commandQueue_;
    daw::infrastructure::threading::SpscRingBuffer<EngineState> stateQueue_;
    GraphEngine graphEngine_;

    // Audio-thread-only state.
    bool isPlaying_{false};
    std::uint64_t playheadFrames_{0};
};

}  // namespace daw::application
