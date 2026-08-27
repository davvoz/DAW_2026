#include "application/mixer.hpp"

#include <cmath>

#include "core/graph/nodes/gain_node.hpp"
#include "core/graph/nodes/pan_node.hpp"

namespace daw::application {

using daw::core::graph::NodeId;
using daw::core::graph::nodes::GainNode;
using daw::core::graph::nodes::PanNode;
using daw::core::routing::MixerBus;
using daw::core::routing::MixerBusId;
using daw::core::routing::MixerChannel;
using daw::core::routing::MixerChannelId;
using daw::core::routing::MixerSend;
using daw::core::routing::MixerSendId;

namespace {
float dbToLinear(float db) { return std::pow(10.0f, db / 20.0f); }

// The node whose output represents a channel's fully-processed signal:
// after PanNode for mono channels (see ARCHITECTURE.md Fase 11, decisione
// 2), otherwise the gain node itself. This is what a send taps and what a
// destination bus receives.
NodeId channelOutputNodeId(const MixerChannel& channel) {
    return channel.panNodeId.value_or(channel.gainNodeId);
}

std::uint32_t channelOutputChannelCount(const MixerChannel& channel) {
    return channel.panNodeId.has_value() ? 2u : channel.numChannels;
}
}  // namespace

Mixer::Mixer(GraphEngine& graph) : graph_(graph) {}

MixerChannelId Mixer::addChannel(std::string name, std::uint32_t numInputChannels, MixerBusId destination) {
    MixerChannel channel;
    channel.name = std::move(name);
    channel.numChannels = numInputChannels;
    channel.gainNodeId = graph_.addNode(std::make_unique<GainNode>(numInputChannels, 1.0f));

    if (numInputChannels == 1) {
        channel.panNodeId = graph_.addNode(std::make_unique<PanNode>(0.0f));
        graph_.connect(channel.gainNodeId, *channel.panNodeId);
    }

    const auto& destinationBus = buses_.at(static_cast<std::uint32_t>(destination));
    graph_.connect(channelOutputNodeId(channel), destinationBus.gainNodeId);

    channels_.push_back(channel);
    return static_cast<MixerChannelId>(channels_.size() - 1);
}

MixerBusId Mixer::addBus(std::string name, std::uint32_t numChannels, MixerBusId destination) {
    MixerBus bus;
    bus.name = std::move(name);
    bus.numChannels = numChannels;
    bus.gainNodeId = graph_.addNode(std::make_unique<GainNode>(numChannels, 1.0f));

    const auto& destinationBus = buses_.at(static_cast<std::uint32_t>(destination));
    graph_.connect(bus.gainNodeId, destinationBus.gainNodeId);

    buses_.push_back(bus);
    return static_cast<MixerBusId>(buses_.size() - 1);
}

MixerBusId Mixer::addMasterBus(std::string name, std::uint32_t numChannels) {
    MixerBus bus;
    bus.name = std::move(name);
    bus.numChannels = numChannels;
    bus.gainNodeId = graph_.addNode(std::make_unique<GainNode>(numChannels, 1.0f));
    graph_.setMaster(bus.gainNodeId);

    buses_.push_back(bus);
    return static_cast<MixerBusId>(buses_.size() - 1);
}

MixerSendId Mixer::addSend(MixerChannelId source, MixerBusId destination, float levelDb) {
    const auto& channel = channels_.at(static_cast<std::uint32_t>(source));
    const auto& destinationBus = buses_.at(static_cast<std::uint32_t>(destination));

    MixerSend send;
    send.source = source;
    send.destination = destination;
    send.levelDb = levelDb;
    send.gainNodeId = graph_.addNode(std::make_unique<GainNode>(channelOutputChannelCount(channel), dbToLinear(levelDb)));

    // Fan-out: channelOutputNodeId(channel) already feeds the channel's
    // primary destination (connected in addChannel()); this second
    // connect() gives that same node a second consumer (see
    // ARCHITECTURE.md Fase 11, decisione 4 — the first real exercise of
    // GraphEngine's fan-out, previously untested).
    graph_.connect(channelOutputNodeId(channel), send.gainNodeId);
    graph_.connect(send.gainNodeId, destinationBus.gainNodeId);

    sends_.push_back(send);
    return static_cast<MixerSendId>(sends_.size() - 1);
}

NodeId Mixer::channelInput(MixerChannelId id) const { return channels_.at(static_cast<std::uint32_t>(id)).gainNodeId; }

NodeId Mixer::channelOutput(MixerChannelId id) const {
    return channelOutputNodeId(channels_.at(static_cast<std::uint32_t>(id)));
}

std::vector<SetNodeParameterCommand> Mixer::setChannelGainDb(MixerChannelId id, float db) {
    channels_.at(static_cast<std::uint32_t>(id)).faderDb = db;
    return recomputeChannelEffectiveGains();
}

std::vector<SetNodeParameterCommand> Mixer::setChannelPan(MixerChannelId id, float pan) {
    auto& channel = channels_.at(static_cast<std::uint32_t>(id));
    channel.pan = pan;
    if (!channel.panNodeId.has_value()) {
        return {};  // stereo channel, no PanNode to address
    }
    return {SetNodeParameterCommand{*channel.panNodeId, PanNode::kPanParameter, pan}};
}

std::vector<SetNodeParameterCommand> Mixer::setChannelMute(MixerChannelId id, bool muted) {
    channels_.at(static_cast<std::uint32_t>(id)).muted = muted;
    return recomputeChannelEffectiveGains();
}

std::vector<SetNodeParameterCommand> Mixer::setChannelSolo(MixerChannelId id, bool soloed) {
    channels_.at(static_cast<std::uint32_t>(id)).soloed = soloed;
    return recomputeChannelEffectiveGains();
}

std::vector<SetNodeParameterCommand> Mixer::setBusGainDb(MixerBusId id, float db) {
    auto& bus = buses_.at(static_cast<std::uint32_t>(id));
    bus.faderDb = db;
    const float effective = bus.muted ? 0.0f : dbToLinear(bus.faderDb);
    return {SetNodeParameterCommand{bus.gainNodeId, GainNode::kGainParameter, effective}};
}

std::vector<SetNodeParameterCommand> Mixer::setBusMute(MixerBusId id, bool muted) {
    auto& bus = buses_.at(static_cast<std::uint32_t>(id));
    bus.muted = muted;
    const float effective = bus.muted ? 0.0f : dbToLinear(bus.faderDb);
    return {SetNodeParameterCommand{bus.gainNodeId, GainNode::kGainParameter, effective}};
}

std::vector<SetNodeParameterCommand> Mixer::setSendLevelDb(MixerSendId id, float db) {
    auto& send = sends_.at(static_cast<std::uint32_t>(id));
    send.levelDb = db;
    return {SetNodeParameterCommand{send.gainNodeId, GainNode::kGainParameter, dbToLinear(db)}};
}

bool Mixer::anyChannelSoloed() const noexcept {
    for (const auto& channel : channels_) {
        if (channel.soloed) return true;
    }
    return false;
}

std::vector<SetNodeParameterCommand> Mixer::recomputeChannelEffectiveGains() {
    // One command per channel every time a mute/solo/gain change happens,
    // not only for channels whose effective value actually changed:
    // recomputes are infrequent (GUI-triggered, not per-block), and posting
    // a handful of harmless redundant commands is simpler than tracking a
    // second "last applied gain" per channel just to suppress them.
    std::vector<SetNodeParameterCommand> commands;
    const bool someSoloed = anyChannelSoloed();
    for (const auto& channel : channels_) {
        const bool audible = someSoloed ? channel.soloed : !channel.muted;
        const float effective = audible ? dbToLinear(channel.faderDb) : 0.0f;
        commands.push_back(SetNodeParameterCommand{channel.gainNodeId, GainNode::kGainParameter, effective});
    }
    return commands;
}

}  // namespace daw::application
