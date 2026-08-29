#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "application/audio_engine.hpp"
#include "application/graph_engine.hpp"
#include "core/routing/mixer_types.hpp"

namespace daw::application {

class Mixer {
public:
    explicit Mixer(GraphEngine& graph);

    [[nodiscard]] daw::core::routing::MixerChannelId addChannel(std::string name, std::uint32_t numInputChannels,
                                                                  daw::core::routing::MixerBusId destination);

    [[nodiscard]] daw::core::routing::MixerBusId addBus(std::string name, std::uint32_t numChannels,
                                                          daw::core::routing::MixerBusId destination);

    [[nodiscard]] daw::core::routing::MixerBusId addMasterBus(std::string name, std::uint32_t numChannels);

    [[nodiscard]] daw::core::routing::MixerSendId addSend(daw::core::routing::MixerChannelId source,
                                                            daw::core::routing::MixerBusId destination,
                                                            float levelDb);

    [[nodiscard]] daw::core::graph::NodeId channelInput(daw::core::routing::MixerChannelId id) const;

    [[nodiscard]] daw::core::graph::NodeId channelOutput(daw::core::routing::MixerChannelId id) const;

    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelGainDb(daw::core::routing::MixerChannelId id,
                                                                          float db);

    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelPan(daw::core::routing::MixerChannelId id,
                                                                       float pan);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelMute(daw::core::routing::MixerChannelId id,
                                                                        bool muted);

    [[nodiscard]] std::vector<SetNodeParameterCommand> setChannelSolo(daw::core::routing::MixerChannelId id,
                                                                        bool soloed);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setBusGainDb(daw::core::routing::MixerBusId id, float db);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setBusMute(daw::core::routing::MixerBusId id, bool muted);
    [[nodiscard]] std::vector<SetNodeParameterCommand> setSendLevelDb(daw::core::routing::MixerSendId id, float db);

    [[nodiscard]] std::span<const daw::core::routing::MixerChannel> channels() const noexcept { return channels_; }
    [[nodiscard]] std::span<const daw::core::routing::MixerBus> buses() const noexcept { return buses_; }

private:

    [[nodiscard]] std::vector<SetNodeParameterCommand> recomputeChannelEffectiveGains();
    [[nodiscard]] bool anyChannelSoloed() const noexcept;

    GraphEngine& graph_;
    std::vector<daw::core::routing::MixerChannel> channels_;
    std::vector<daw::core::routing::MixerBus> buses_;
    std::vector<daw::core::routing::MixerSend> sends_;
};

}
