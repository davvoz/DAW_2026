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
// Jumps the playhead directly to `positionSeconds` (Transport::seekToSeconds
// already existed since Fase 8; nothing posted it through the command queue
// until now — see ARCHITECTURE.md, "Arrangement view unificata"). Valid
// whether currently playing or stopped, same as Transport's own contract.
struct SeekCommand {
    double positionSeconds{0.0};
};
struct SetNodeParameterCommand {
    daw::core::graph::NodeId nodeId{};
    daw::core::graph::NodeParameterId parameterId{};
    float value{0.0f};
};
// Enables/disables Transport's own loop wrapping (Fase 8's
// loopEnabled_/loopCursor_ — already fully implemented in
// core::transport::Transport::advance(), just never driven by anything
// upstream of a test until now). Independent of SetLoopRegionCommand below:
// toggling this alone re-uses whatever region was last set.
struct SetLoopEnabledCommand {
    bool enabled{false};
};
// Sets Transport's loop region in project seconds (FreeSync mode — the
// Arrangement timeline is laid out in seconds, not beats, see
// ArrangementView::pixelsPerSecond_), independent of whether looping is
// currently enabled.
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

// Transport + IO glue: owns the lock-free command/state queues, a real
// core::transport::Transport (post-Fase 14 — see ARCHITECTURE.md, "motore
// unico"), and the GraphEngine that does the actual audio processing (Phase
// 3). AudioEngine itself knows nothing about topological sort or buffer
// pooling — that's GraphEngine's single responsibility — and GraphEngine
// knows nothing about commands, state reporting, or IAudioDeviceIO. Before
// Phase 3 this class synthesized a sine wave inline; that responsibility
// has moved entirely into the graph (an OscillatorSourceNode, see
// core/graph/nodes/), which is exactly the substitution flagged as pending
// in the Phase 2 review.
//
// Before this increment, onAudioBlock() passed every GraphEngine a
// default-constructed (frozen at 0) TransportSnapshot — a documented
// placeholder since Fase 9 ("AudioEngine non viene cablato a Transport in
// questa fase"). PlayCommand/StopCommand now drive a real Transport
// (Fase 8) instead of a bare bool/counter pair, so any node that reads
// AudioBlockContext::transport.positionSeconds for real (ClipPlayerNode,
// MidiClipPlayerNode) finally sees a real, advancing position when played
// through this engine — the reason every GUI playback controller before
// this increment had to build its own private GraphEngine + manual
// playhead instead of sharing one real engine.
class AudioEngine final : public daw::core::audio_io::IAudioCallback {
public:
    explicit AudioEngine(std::uint32_t maxFramesPerBlock);

    // Setup-phase only: build the graph through graph(), optionally replace
    // the default (120 BPM constant) tempoMap(), then call prepare(), then
    // open the audio stream. Never call concurrently with onAudioBlock().
    [[nodiscard]] GraphEngine& graph() noexcept { return graphEngine_; }

    // Setup-phase only, same contract as graph() above: defaults to a
    // single 120 BPM point (TempoMap's own default). No project/tempo
    // container owns this yet (a future ProjectManager will, per Fase 9
    // decisione 4) — AudioEngine owning one directly is what actually lets
    // Transport::advance() (which requires a TempoMap reference every
    // block) run today, without inventing that container prematurely.
    [[nodiscard]] daw::core::tempo::TempoMap& tempoMap() noexcept { return tempoMap_; }

    // Setup-phase only, same contract as tempoMap() above: defaults to a
    // single 4/4 point (TimeSignatureMap's own default). Read every block
    // in onAudioBlock() to populate TransportSnapshot::timeSigNumerator/
    // timeSigDenominator/timeSigValid — the same "one real container, read
    // live" pattern tempoMap_ already established, not a second parallel
    // mechanism.
    [[nodiscard]] daw::core::tempo::TimeSignatureMap& timeSignatureMap() noexcept { return timeSignatureMap_; }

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
    daw::core::tempo::TempoMap tempoMap_;
    daw::core::tempo::TimeSignatureMap timeSignatureMap_;

    // Audio-thread-only state (transport_ is written only from
    // applyCommand()/onAudioBlock(), both of which only ever run on the
    // audio thread — commands cross from the controlling thread through
    // commandQueue_ first, the same single-writer contract Transport's own
    // class comment already documents).
    daw::core::transport::Transport transport_;
    double sampleRate_{48000.0};
};

}  // namespace daw::application
