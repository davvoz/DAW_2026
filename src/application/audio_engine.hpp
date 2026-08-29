#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "application/graph_engine.hpp"
#include "core/audio_io/i_audio_device_io.hpp"
#include "core/graph/node_id.hpp"
#include "core/looping/loop_region.hpp"
#include "core/tempo/tempo_map.hpp"
#include "core/tempo/time_signature_map.hpp"
#include "core/transport/transport.hpp"
#include "infrastructure/threading/spsc_ring_buffer.hpp"

namespace daw::application {

struct PlayCommand {};
struct StopCommand {};

struct SeekCommand {
    double positionSeconds{0.0};
};
struct SetNodeParameterCommand {
    daw::core::graph::NodeId nodeId{};
    daw::core::graph::NodeParameterId parameterId{};
    float value{0.0f};
};

struct SetLoopEnabledCommand {
    bool enabled{false};
};

struct SetLoopRegionCommand {
    double startSeconds{0.0};
    double endSeconds{0.0};
};

using EngineCommand =
    std::variant<PlayCommand, StopCommand, SeekCommand, SetNodeParameterCommand, SetLoopEnabledCommand, SetLoopRegionCommand>;

struct EngineState {
    std::uint64_t playheadFrames{0};
    float peakLevel{0.0f};
    bool isPlaying{false};
};

class AudioEngine final : public daw::core::audio_io::IAudioCallback {
public:
    explicit AudioEngine(std::uint32_t maxFramesPerBlock);

    [[nodiscard]] GraphEngine& graph() noexcept { return graphEngine_; }

    [[nodiscard]] daw::core::tempo::TempoMap& tempoMap() noexcept { return tempoMap_; }

    [[nodiscard]] daw::core::tempo::TimeSignatureMap& timeSignatureMap() noexcept { return timeSignatureMap_; }

    void prepare(double sampleRate) noexcept;

    [[nodiscard]] bool postCommand(EngineCommand command);

    [[nodiscard]] std::optional<EngineState> latestState();

    void onAudioBlock(std::span<float* const> outputs, std::uint32_t numFrames) noexcept override;

private:
    void applyCommand(const EngineCommand& command) noexcept;
    void publishState(float peakLevel) noexcept;
    void writeSilence(std::span<float* const> outputs, std::uint32_t numFrames) noexcept;

    daw::infrastructure::threading::SpscRingBuffer<EngineCommand> commandQueue_;
    daw::infrastructure::threading::SpscRingBuffer<EngineState> stateQueue_;
    GraphEngine graphEngine_;
    daw::core::tempo::TempoMap tempoMap_;
    daw::core::tempo::TimeSignatureMap timeSignatureMap_;

    daw::core::transport::Transport transport_;
    double sampleRate_{48000.0};
};

}
