#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "core/graph/node_id.hpp"

namespace daw::core::routing {

// Opaque handles for mixer entities, distinct from NodeId: a single mixer
// channel owns *several* graph nodes (gain, optionally pan, optionally a
// send gain) — see ARCHITECTURE.md Fase 11, decisione 1 — so callers need a
// stable identity for "the channel", not just one of its underlying nodes.
enum class MixerChannelId : std::uint32_t {};
enum class MixerBusId : std::uint32_t {};
enum class MixerSendId : std::uint32_t {};

// A mixer channel: one audio source (mono or stereo) routed through a
// GainNode and, for mono sources only, a PanNode (see ARCHITECTURE.md Fase
// 11, decisione 2 — stereo channels get no balance control this phase, no
// such DSP node exists yet). `panNodeId` is nullopt for stereo channels.
struct MixerChannel {
    std::string name;
    daw::core::graph::NodeId gainNodeId{};
    std::optional<daw::core::graph::NodeId> panNodeId;
    std::uint32_t numChannels{1};

    float faderDb{0.0f};
    float pan{0.0f};  // -1.0 (left) .. +1.0 (right); ignored for stereo channels
    bool muted{false};
    bool soloed{false};
};

// A mixer bus: a summing point (group bus, aux bus, or master) — just a
// GainNode positioned in the graph, same principle as Fase 3 decision 3
// ("Bus/Master are not separate classes"). No `soloed` field: solo logic
// this phase only silences non-soloed *channels* (see ARCHITECTURE.md Fase
// 11, decisione 3) — a bus's own mute is independent and simple (mute ->
// gain 0), but bus-level solo is not implemented, so there's nothing to
// store for it.
struct MixerBus {
    std::string name;
    daw::core::graph::NodeId gainNodeId{};
    std::uint32_t numChannels{2};

    float faderDb{0.0f};
    bool muted{false};
};

// A send: a parallel tap from a channel's post-fader output to a bus,
// through its own GainNode (see ARCHITECTURE.md Fase 11, decisione 4).
struct MixerSend {
    daw::core::graph::NodeId gainNodeId{};
    MixerChannelId source{};
    MixerBusId destination{};
    float levelDb{0.0f};
};

}  // namespace daw::core::routing
