#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "application/audio_engine.hpp"
#include "application/graph_engine.hpp"
#include "core/routing/mixer_types.hpp"

namespace daw::application {

// Builds and manages a channel -> bus -> master mixing topology on top of
// GraphEngine, reusing GainNode/PanNode exclusively (see ARCHITECTURE.md
// Fase 11) — no new DSP node types. Setup methods (addChannel/addBus/
// addMasterBus/addSend) mirror GraphEngine's own setup-thread-only contract
// (see graph_engine.hpp): callable only from the one designated writer
// thread, but — since GraphEngine grew a live-editing capability — no
// longer restricted to running only before the first GraphEngine::build();
// safe to call while the audio thread concurrently processes, as long as a
// build() follows before the change needs to be audible.
//
// Runtime setters (setChannelGainDb/setChannelMute/setChannelSolo/
// setSendLevelDb) do NOT touch the audio thread themselves —
// GraphEngine::routeParameterCommand() is documented audio-thread-only,
// and Mixer has no queue of its own. Instead they update this object's own
// bookkeeping and return the SetNodeParameterCommand(s) the caller must
// post through its own AudioEngine::postCommand() for the change to take
// effect (see ARCHITECTURE.md Fase 11, decisione 1) — this keeps Mixer
// testable without a real AudioEngine/command queue, and keeps the
// dependency direction the same as everywhere else in this codebase
// (AudioEngine owns GraphEngine, not the reverse).
class Mixer {
public:
    explicit Mixer(GraphEngine& graph);

    // --- Setup-thread-only, call before GraphEngine::build(). ---

    // Creates a channel with its own GainNode (and, for mono sources only,
    // a PanNode — see ARCHITECTURE.md Fase 11, decisione 2) routed into
    // `destination`. Returns the channel's id; use channelInput() to find
    // where to graph().connect() your own source node.
    [[nodiscard]] daw::core::routing::MixerChannelId addChannel(std::string name, std::uint32_t numInputChannels,
                                                                  daw::core::routing::MixerBusId destination);

    // Creates a bus (group or aux) with its own GainNode, routed into
    // `destination`.
    [[nodiscard]] daw::core::routing::MixerBusId addBus(std::string name, std::uint32_t numChannels,
                                                          daw::core::routing::MixerBusId destination);

    // Creates the one terminal bus and calls graph().setMaster() on it.
    [[nodiscard]] daw::core::routing::MixerBusId addMasterBus(std::string name, std::uint32_t numChannels);

    // Post-fader send: taps `source`'s output (after its own gain/pan) into
    // a new GainNode also routed to `destination` — the same node that
    // already feeds `source`'s primary destination now feeds two consumers
    // (see ARCHITECTURE.md Fase 11, decisione 4).
    [[nodiscard]] daw::core::routing::MixerSendId addSend(daw::core::routing::MixerChannelId source,
                                                            daw::core::routing::MixerBusId destination,
                                                            float levelDb);

    // Where to graph().connect() an upstream source node (e.g. a
    // ClipPlayerNode or Vst3PluginInstance) into this channel.
    [[nodiscard]] daw::core::graph::NodeId channelInput(daw::core::routing::MixerChannelId id) const;

    // The node whose output represents this channel's fully-processed
    // signal — after PanNode for mono channels (see ARCHITECTURE.md Fase
    // 11, decisione 2), otherwise the gain node itself. This is what
    // addChannel() already connects to the channel's destination bus
    // internally; exposed so a caller can graph().disconnect() that same
    // edge later (e.g. to retire a whole track in one edge cut — see
    // PlaybackEngine::removeTrack()) without needing to know PanNode's
    // involvement is even a thing.
    [[nodiscard]] daw::core::graph::NodeId channelOutput(daw::core::routing::MixerChannelId id) const;

    // --- Runtime: callable any time; return commands to post, see class comment. ---

    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelGainDb(daw::core::routing::MixerChannelId id,
                                                                          float db);
    // No-op (returns empty) for a stereo channel, which has no PanNode.
    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelPan(daw::core::routing::MixerChannelId id,
                                                                       float pan);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelMute(daw::core::routing::MixerChannelId id,
                                                                        bool muted);
    // Soloing any channel silences every other non-soloed channel;
    // un-soloing the last soloed channel restores everyone.
    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelSolo(daw::core::routing::MixerChannelId id,
                                                                        bool soloed);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setBusGainDb(daw::core::routing::MixerBusId id, float db);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setBusMute(daw::core::routing::MixerBusId id, bool muted);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setSendLevelDb(daw::core::routing::MixerSendId id, float db);

    // --- Read-only, any thread that isn't the audio thread (e.g. a GUI
    // rendering current fader/pan/mute/solo state — Fase 14). Ids are
    // literally indices into these vectors (see addChannel()/addBus()), so
    // MixerChannelId{i}/MixerBusId{i} for the i-th element returned here is
    // always the id to pass back into the setters above. ---

    [[nodiscard]] std::span<const daw::core::routing::MixerChannel> channels() const noexcept { return channels_; }
    [[nodiscard]] std::span<const daw::core::routing::MixerBus> buses() const noexcept { return buses_; }

private:
    // Recomputes every channel's effective gain (fader + mute + solo) and
    // returns a command for each one whose value actually changed. Called
    // by setChannelGainDb/setChannelMute/setChannelSolo — solo's whole
    // point is that toggling one channel can change every other channel's
    // effective gain, not just the one touched.
    [[nodiscard]] std::vector<SetNodeParameterCommand> recomputeChannelEffectiveGains();
    [[nodiscard]] bool anyChannelSoloed() const noexcept;

    GraphEngine& graph_;
    std::vector<daw::core::routing::MixerChannel> channels_;
    std::vector<daw::core::routing::MixerBus> buses_;
    std::vector<daw::core::routing::MixerSend> sends_;
};

}  // namespace daw::application
