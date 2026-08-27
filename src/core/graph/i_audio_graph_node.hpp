#pragma once

#include <cstdint>
#include <span>

#include "core/graph/transport_snapshot.hpp"

namespace daw::core::graph {

// Non-owning view over one audio block. Populated by the engine for each
// callback; nodes must not retain pointers beyond the call to process().
struct AudioBlockContext {
    std::span<const float* const> inputs;   // per-channel input pointers, numFrames samples each
    std::span<float* const> outputs;        // per-channel output pointers, numFrames samples each
    std::uint32_t numFrames{0};
    double sampleRate{0.0};

    // Transport state at the start of this block — added in Fase 9 (as a
    // bare timelinePositionSeconds double) for clip playback nodes, which
    // need to know "where" they are without depending on a Transport
    // directly (that would leak an application-layer concept into Core;
    // see ARCHITECTURE.md Fase 9, decisione 3). Widened to TransportSnapshot
    // in Fase 10 because plugin hosting (VST3 ProcessContext / CLAP
    // clap_event_transport) needs integer sample position, tempo, time
    // signature and playback-state flags, not just seconds — see
    // ARCHITECTURE.md Fase 10, decisione 1. Supplied by whoever drives
    // GraphEngine::processBlock(), not computed by GraphEngine itself.
    // Nodes that don't care about transport (Gain, Pan, Oscillator, ...)
    // simply ignore it.
    TransportSnapshot transport;
};

// Opaque per-node parameter identifier. Meaning is defined by each concrete
// node type (e.g. GainNode's parameter 0 is "gain"); unrecognized IDs are
// ignored by convention, not an error, since the caller (a command routed by
// NodeId, or automation in a later phase) doesn't know the concrete node
// type it's addressing.
enum class NodeParameterId : std::uint32_t {};

// One node in the audio graph (Phase 3 introduces the graph itself; this
// phase only fixes the contract every future node — clip, warp, plugin
// chain, gain, pan, bus, master — must satisfy).
class IAudioGraphNode {
public:
    virtual ~IAudioGraphNode() = default;

    // Called on the real-time audio thread, once per block, in topological
    // order. Implementations must not allocate, lock, throw, or block.
    virtual void process(const AudioBlockContext& context) noexcept = 0;

    [[nodiscard]] virtual std::uint32_t numInputChannels() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t numOutputChannels() const noexcept = 0;

    // Realtime-safe: called from the audio thread only, driven by the
    // GUI->audio command queue (Phase 2) or sample-accurate automation
    // (Phase 13). Every node — built-in (Gain, Pan, ...) or hosted plugin
    // (IPluginInstance) — shares this one mechanism, so routing a command by
    // NodeId never needs to know the concrete node type.
    virtual void setParameterRealtime(NodeParameterId id, float value) noexcept = 0;
};

}  // namespace daw::core::graph
